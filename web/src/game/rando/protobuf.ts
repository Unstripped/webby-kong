// A small proto3 reader for the randomizer's FillResult: parses the message declarations of a vendored .proto file
// and decodes wire bytes into plain objects keyed by the .proto field names.
// - Types the file does not declare as messages (the `common.*` enums it imports) decode as enum varints, so only
//   the file with the messages is vendored. Enum values stay raw integers (the randomizer writes its Python enum
//   values there, not the .proto enum's).
// - Defaults as proto3 defines them: absent scalars are 0 / '' / false, repeated fields [], maps {}, messages
//   undefined. `optional` scalars stay undefined when absent.
// - 64-bit integers decode to bigint; sint32/sint64 are zigzag; repeated scalars accept packed and unpacked.

type Scalar =
  | 'double' | 'float' | 'int32' | 'int64' | 'uint32' | 'uint64' | 'sint32' | 'sint64'
  | 'fixed32' | 'fixed64' | 'sfixed32' | 'sfixed64' | 'bool' | 'string' | 'bytes';

const SCALARS: Record<string, true> = {
  double: true, float: true, int32: true, int64: true, uint32: true, uint64: true, sint32: true, sint64: true,
  fixed32: true, fixed64: true, sfixed32: true, sfixed64: true, bool: true, string: true, bytes: true,
};
const VARINTS: Record<string, true> = { int32: true, int64: true, uint32: true, uint64: true, sint32: true, sint64: true, bool: true };

interface Field {
  name: string;
  type: string; // scalar, message name or enum name
  label: 'single' | 'optional' | 'repeated' | 'map';
  key?: string; // map key scalar
}

export interface Schema {
  messages: Map<string, Map<number, Field>>;
}

// maps decode as ProtoObject keyed by the stringified key
export type ProtoValue = number | bigint | boolean | string | Uint8Array | ProtoObject | ProtoValue[] | undefined;
export interface ProtoObject {
  [field: string]: ProtoValue;
}

// message declarations of one .proto file (nested messages are not used by fill_result.proto and not supported)
export function parseProto(text: string): Schema {
  const src = text.replace(/\/\*[\s\S]*?\*\//g, ' ').replace(/\/\/[^\n]*/g, ' ');
  const tokens = src.match(/[A-Za-z_][\w.]*|\d+|[{}<>=;,[\]()"]|"[^"]*"/g) ?? [];
  const messages = new Map<string, Map<number, Field>>();
  let i = 0;
  const skipStatement = () => {
    while (i < tokens.length && tokens[i] !== ';') i++;
    i++;
  };
  const skipBlock = () => {
    let depth = 0;
    do {
      if (tokens[i] === '{') depth++;
      else if (tokens[i] === '}') depth--;
      i++;
    } while (depth > 0 && i < tokens.length);
  };
  const parseFields = (fields: Map<number, Field>) => {
    // at the token after '{'
    while (i < tokens.length && tokens[i] !== '}') {
      const t = tokens[i]!;
      if (t === 'reserved' || t === 'option') {
        skipStatement();
      } else if (t === 'oneof') {
        i += 2; // oneof <name>
        if (tokens[i] !== '{') throw new Error('proto: oneof without a block');
        i++;
        parseFields(fields);
        i++; // '}'
      } else if (t === 'message' || t === 'enum') {
        throw new Error('proto: nested ' + t + ' is not supported');
      } else {
        let label: Field['label'] = 'single';
        let type: string;
        let key: string | undefined;
        if (t === 'repeated' || t === 'optional') {
          label = t;
          i++;
        }
        if (tokens[i] === 'map') {
          // map < key , value >
          key = tokens[i + 2];
          type = tokens[i + 4]!;
          label = 'map';
          i += 6;
        } else {
          type = tokens[i]!;
          i++;
        }
        const name = tokens[i]!;
        if (tokens[i + 1] !== '=') throw new Error('proto: bad field ' + name);
        const num = Number(tokens[i + 2]);
        i += 3;
        fields.set(num, { name, type: type.replace(/^.*\./, ''), label, key });
        skipStatement(); // field options up to ';'
      }
    }
  };
  while (i < tokens.length) {
    const t = tokens[i]!;
    if (t === 'message') {
      const name = tokens[i + 1]!;
      i += 2;
      if (tokens[i] !== '{') throw new Error('proto: message ' + name + ' without a block');
      i++;
      const fields = new Map<number, Field>();
      parseFields(fields);
      i++;
      messages.set(name, fields);
    } else if (t === 'enum' || t === 'service') {
      i += 2;
      skipBlock();
    } else {
      skipStatement(); // syntax, package, import, option
    }
  }
  return { messages };
}

class Reader {
  pos = 0;
  readonly buf: Uint8Array;
  readonly end: number;

  constructor(buf: Uint8Array, end = buf.length) {
    this.buf = buf;
    this.end = end;
  }

  varint(): bigint {
    let result = 0n;
    let shift = 0n;
    for (;;) {
      if (this.pos >= this.end) throw new Error('proto: truncated varint');
      const b = this.buf[this.pos++]!;
      result |= BigInt(b & 0x7f) << shift;
      if (!(b & 0x80)) return result;
      shift += 7n;
      if (shift > 63n) throw new Error('proto: varint too long');
    }
  }

  bytes(n: number): Uint8Array {
    if (this.pos + n > this.end) throw new Error('proto: truncated field');
    const out = this.buf.subarray(this.pos, this.pos + n);
    this.pos += n;
    return out;
  }

  skip(wire: number): void {
    if (wire === 0) this.varint();
    else if (wire === 1) this.bytes(8);
    else if (wire === 2) this.bytes(Number(this.varint()));
    else if (wire === 5) this.bytes(4);
    else throw new Error('proto: unsupported wire type ' + wire);
  }
}

const utf8 = new TextDecoder();

function fromVarint(type: string, v: bigint): number | bigint | boolean {
  switch (type) {
    case 'int64':
      return BigInt.asIntN(64, v);
    case 'uint64':
      return BigInt.asUintN(64, v);
    case 'sint64':
      return (v >> 1n) ^ -(v & 1n);
    case 'sint32':
      return Number((v >> 1n) ^ -(v & 1n));
    case 'bool':
      return v !== 0n;
    case 'uint32':
      return Number(BigInt.asUintN(32, v));
    default: // int32 and enums: two's complement over 64 bits
      return Number(BigInt.asIntN(32, v));
  }
}

function isVarintType(schema: Schema, type: string): boolean {
  if (SCALARS[type]) return !!VARINTS[type];
  return !schema.messages.has(type); // enum
}

function fixedWidth(type: string): 4 | 8 | 0 {
  if (type === 'float' || type === 'fixed32' || type === 'sfixed32') return 4;
  if (type === 'double' || type === 'fixed64' || type === 'sfixed64') return 8;
  return 0;
}

function readFixed(type: string, b: Uint8Array): number | bigint {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  switch (type as Scalar) {
    case 'float':
      return v.getFloat32(0, true);
    case 'double':
      return v.getFloat64(0, true);
    case 'fixed32':
      return v.getUint32(0, true);
    case 'sfixed32':
      return v.getInt32(0, true);
    case 'fixed64':
      return v.getBigUint64(0, true);
    default:
      return v.getBigInt64(0, true);
  }
}

function defaultOf(schema: Schema, type: string): ProtoValue {
  if (schema.messages.has(type)) return undefined;
  if (type === 'string') return '';
  if (type === 'bytes') return new Uint8Array(0);
  if (type === 'bool') return false;
  if (type === 'int64' || type === 'uint64' || type === 'sint64' || type === 'fixed64' || type === 'sfixed64') return 0n;
  return 0;
}

// one value of `type` from the reader; wire is the field's wire type
function readValue(schema: Schema, type: string, wire: number, r: Reader): ProtoValue {
  if (schema.messages.has(type)) {
    if (wire !== 2) throw new Error('proto: message ' + type + ' with wire type ' + wire);
    const len = Number(r.varint());
    return decodeMessage(schema, type, r.buf, r.pos, (r.pos += len));
  }
  if (type === 'string') return utf8.decode(r.bytes(Number(r.varint())));
  if (type === 'bytes') return r.bytes(Number(r.varint())).slice();
  const width = fixedWidth(type);
  if (width) return readFixed(type, r.bytes(width));
  return fromVarint(type, r.varint());
}

function decodeMessage(schema: Schema, type: string, buf: Uint8Array, start: number, end: number): ProtoObject {
  const fields = schema.messages.get(type);
  if (!fields) throw new Error('proto: unknown message ' + type);
  const out: ProtoObject = {};
  for (const f of fields.values()) {
    if (f.label === 'repeated') out[f.name] = [];
    else if (f.label === 'map') out[f.name] = {};
    else if (f.label === 'single') out[f.name] = defaultOf(schema, f.type);
  }
  const r = new Reader(buf, end);
  r.pos = start;
  while (r.pos < end) {
    const tag = Number(r.varint());
    const num = tag >>> 3;
    const wire = tag & 7;
    const f = fields.get(num);
    if (!f) {
      r.skip(wire);
      continue;
    }
    if (f.label === 'map') {
      if (wire !== 2) throw new Error('proto: map ' + f.name + ' with wire type ' + wire);
      const len = Number(r.varint());
      const entryEnd = r.pos + len;
      let key: ProtoValue = defaultOf(schema, f.key!);
      let value: ProtoValue = defaultOf(schema, f.type);
      while (r.pos < entryEnd) {
        const t = Number(r.varint());
        if (t >>> 3 === 1) key = readValue(schema, f.key!, t & 7, r);
        else if (t >>> 3 === 2) value = readValue(schema, f.type, t & 7, r);
        else r.skip(t & 7);
      }
      r.pos = entryEnd;
      (out[f.name] as ProtoObject)[String(key)] = value;
    } else if (f.label === 'repeated') {
      const list = out[f.name] as ProtoValue[];
      const packable = isVarintType(schema, f.type) || fixedWidth(f.type) !== 0;
      if (packable && wire === 2) {
        const len = Number(r.varint());
        const packedEnd = r.pos + len;
        const width = fixedWidth(f.type);
        while (r.pos < packedEnd) {
          list.push(width ? readFixed(f.type, r.bytes(width)) : fromVarint(f.type, r.varint()));
        }
      } else {
        list.push(readValue(schema, f.type, wire, r));
      }
    } else {
      out[f.name] = readValue(schema, f.type, wire, r);
    }
  }
  return out;
}

export function decode(schema: Schema, type: string, bytes: Uint8Array): ProtoObject {
  return decodeMessage(schema, type, bytes, 0, bytes.length);
}
