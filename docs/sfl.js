/* sfl.js - FTDX10 .SFL container format and patch-program runner.
 *
 * Part of the FTDX10 Spectral DNR browser patcher.
 * Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * The .SFL container format (see also the project's tools/sfl_decode.py
 * and tools/sfl_repack.py):
 *   0x000  512-byte comment box, copied through unchanged
 *   0x200  64-byte tag line "<TAG> <total_size> <CRC32-hex>", space padded
 *   0x240  payload, obfuscated with a period-43 additive key
 * The tag CRC is the standard CRC-32/ISO-HDLC over the ENCODED payload
 * with the 4-byte salt appended (identical to the project's
 * zlib.crc32(salt, zlib.crc32(payload)) chaining).
 *
 * A patch program is an ordered list of instructions producing the new
 * payload from the visitor's decoded payload:
 *   ["c", srcOffset, length]   copy bytes from the decoded input payload
 *   ["i", base64Data]          insert our stored bytes at this position
 */
(function (root, factory) {
  'use strict';
  var SFL = factory();
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = SFL;          /* Node tests */
  } else {
    root.SFL = SFL;                /* browser */
  }
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

  var KEY = new Uint8Array([
    0x1e, 0x27, 0x1b, 0x12, 0x11, 0x16, 0x19, 0x17,
    0x24, 0x25, 0x29, 0x1c, 0x0d, 0x0b, 0x06, 0x04,
    0x03, 0x01, 0x02, 0x05, 0x07, 0x0c, 0x0e, 0x0f,
    0x18, 0x1d, 0x20, 0x22, 0x2a, 0x2b, 0x08, 0x09,
    0x0a, 0x10, 0x13, 0x14, 0x15, 0x1a, 0x1f, 0x21,
    0x28, 0x23, 0x26
  ]);
  var SALT = new Uint8Array([0xa6, 0xec, 0x9e, 0x13]);
  var PAYLOAD_OFF = 0x240;
  var TAG_LEN = 64;

  function deobfuscate(enc) {
    var out = new Uint8Array(enc.length);
    for (var i = 0; i < enc.length; i++) {
      out[i] = (enc[i] - KEY[i % KEY.length]) & 0xFF;
    }
    return out;
  }

  function obfuscate(plain) {
    var out = new Uint8Array(plain.length);
    for (var i = 0; i < plain.length; i++) {
      out[i] = (plain[i] + KEY[i % KEY.length]) & 0xFF;
    }
    return out;
  }

  /* ---- CRC-32/ISO-HDLC (the zip crc32) ---- */
  var CRC_TABLE = (function () {
    var t = new Uint32Array(256);
    for (var n = 0; n < 256; n++) {
      var c = n;
      for (var k = 0; k < 8; k++) {
        c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
      }
      t[n] = c >>> 0;
    }
    return t;
  })();

  /* raw CRC-32 register walk; seed is the register (0xFFFFFFFF to start).
   * Returns the register, NOT yet the standard final XOR - sflChecksum
   * below explains where the inversion happens. */
  function crc32State(bytes, seed) {
    var c = (seed === undefined ? 0xFFFFFFFF : seed) >>> 0;
    for (var i = 0; i < bytes.length; i++) {
      c = CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
    }
    return c >>> 0;
  }

  /* the standard (zip) CRC-32 */
  function crc32(bytes) {
    return (crc32State(bytes, 0xFFFFFFFF) ^ 0xFFFFFFFF) >>> 0;
  }

  /* The .SFL tag checksum: standard CRC-32/ISO-HDLC over
   * (encoded payload || SALT). Chaining zlib's crc32 the way the project
   * tools do lands on the same register continuation, and the value that
   * goes into the tag is the XOR-ed register - what Python's
   * zlib.crc32(salt, zlib.crc32(payload)) returns. */
  function sflChecksum(enc) {
    var c = crc32State(enc, 0xFFFFFFFF);
    c = crc32State(SALT, c);
    return (c ^ 0xFFFFFFFF) >>> 0;
  }

  function ascii(u8, from, to) {
    var s = '';
    for (var i = from; i < to; i++) { s += String.fromCharCode(u8[i]); }
    return s;
  }

  function fromAscii(s) {
    var u = new Uint8Array(s.length);
    for (var i = 0; i < s.length; i++) { u[i] = s.charCodeAt(i) & 0xFF; }
    return u;
  }

  /* Rewrite size and CRC inside the 64-byte tag line, keeping its layout:
   * the size is right-aligned in its field and width changes are absorbed
   * from the space run before it. */
  function rewriteTag(tag, total, crc) {
    var s = ascii(tag, 0, tag.length);
    var m = /^([A-Z]{2}) +(\d+) +([0-9A-Fa-f]{8})/.exec(s);
    if (!m) { throw new Error('unrecognised tag line'); }
    var s0 = m.index + m[1].length + 1;
    while (s[s0] === ' ') { s0++; }
    var s1 = s0;
    while (s[s1] >= '0' && s[s1] <= '9') { s1++; }
    var sizeS = String(total);
    var d = sizeS.length - (s1 - s0);
    if (d > 0) {
      var pre = s.slice(0, s0);
      var pad = pre.length - pre.replace(/ +$/, '').length;
      if (pad < d) { throw new Error('no padding room for size field'); }
      s = s.slice(0, s0 - d) + sizeS + s.slice(s1);
    } else if (d < 0) {
      s = s.slice(0, s0) + new Array(-d + 1).join(' ') + sizeS + s.slice(s1);
    } else {
      s = s.slice(0, s0) + sizeS + s.slice(s1);
    }
    /* locate the 8 hex digits again after the edit: they are the last 8
     * characters matched by m2[0] */
    var m2 = /^([A-Z]{2}) +(\d+) +([0-9A-Fa-f]{8})/.exec(s);
    var c0 = m2.index + m2[0].length - 8;
    var hex = ('00000000' + (crc >>> 0).toString(16).toUpperCase()).slice(-8);
    s = s.slice(0, c0) + hex + s.slice(c0 + 8);
    return fromAscii(s);
  }

  /* Rebuild a whole .SFL: original header + tag with new size/CRC + payload */
  function repack(original, payloadPlain) {
    if (original.length < PAYLOAD_OFF) {
      throw new Error('file too small to be an .SFL');
    }
    var enc = obfuscate(payloadPlain);
    var crc = sflChecksum(enc);
    var total = PAYLOAD_OFF + enc.length;
    var tag = rewriteTag(original.subarray(0x200, 0x200 + TAG_LEN), total, crc);
    var out = new Uint8Array(total);
    out.set(original.subarray(0, 0x200), 0);
    out.set(tag, 0x200);
    out.set(enc, PAYLOAD_OFF);
    return out;
  }

  function b64ToBytes(str) {
    var BIN = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
    var clean = str.replace(/=+$/, '');
    var out = new Uint8Array(Math.floor(clean.length * 3 / 4));
    var o = 0, buffer = 0, nbits = 0;
    for (var i = 0; i < clean.length; i++) {
      var v = BIN.indexOf(clean[i]);
      if (v < 0) { throw new Error('bad base64 character'); }
      buffer = (buffer << 6) | v;
      nbits += 6;
      if (nbits >= 8) {
        nbits -= 8;
        out[o++] = (buffer >> nbits) & 0xFF;
      }
    }
    return out.subarray(0, o);
  }

  /* Execute a patch program over the decoded payload P; returns the new
   * payload. Bounds-checked; throws on any malformed instruction. */
  function runProg(prog, P) {
    var out = [];
    var total = 0;
    for (var i = 0; i < prog.length; i++) {
      var ins = prog[i];
      if (ins[0] === 'c') {
        var src = ins[1], len = ins[2];
        if (!Number.isInteger(src) || !Number.isInteger(len) || len <= 0 ||
            src < 0 || src + len > P.length) {
          throw new Error('copy instruction out of bounds at ' + i);
        }
        out.push(P.subarray(src, src + len));
        total += len;
      } else if (ins[0] === 'i') {
        var data = b64ToBytes(ins[1]);
        if (data.length === 0) { throw new Error('empty insert at ' + i); }
        out.push(data);
        total += data.length;
      } else {
        throw new Error('unknown instruction at ' + i);
      }
    }
    var result = new Uint8Array(total), off = 0;
    for (var j = 0; j < out.length; j++) {
      result.set(out[j], off);
      off += out[j].length;
    }
    return result;
  }

  function toHex(buf) {
    var b = new Uint8Array(buf), s = '';
    for (var i = 0; i < b.length; i++) {
      s += (b[i] < 0x10 ? '0' : '') + b[i].toString(16);
    }
    return s;
  }

  /* SHA-256 hex of a Uint8Array using the browser's crypto.subtle. */
  function sha256Hex(u8) {
    if (!(globalThis.crypto && globalThis.crypto.subtle)) {
      return Promise.reject(
        new Error('crypto.subtle is not available in this browser'));
    }
    return globalThis.crypto.subtle.digest('SHA-256', u8)
      .then(function (d) { return toHex(new Uint8Array(d)); });
  }

  /* Recognise a file by SHA-256 only - never by name. Returns
   *   {kind: 'input', role, name}      a stock file we can patch
   *   {kind: 'release', name}          one of our finished files
   *   {kind: 'unchanged', name}        a Yaesu file this project doesn't change
   *   {kind: 'sq9pd', name}            one of SQ9PD's modified files
   *   {kind: 'unknown'}                anything else */
  function classify(shaHex, data) {
    var i;
    for (i = 0; i < data.inputs.length; i++) {
      if (data.inputs[i].sha256 === shaHex) {
        if (data.inputs[i].role === 'YAESU_UNCHANGED') {
          return { kind: 'unchanged', name: data.inputs[i].name };
        }
        return { kind: 'input', role: data.inputs[i].role,
                 name: data.inputs[i].name };
      }
    }
    for (i = 0; i < data.releases.length; i++) {
      if (data.releases[i].sha256 === shaHex) {
        return { kind: 'release', name: data.releases[i].name };
      }
    }
    var mod = data.sq9pd || [];
    for (i = 0; i < mod.length; i++) {
      if (mod[i].sha256 === shaHex) {
        return { kind: 'sq9pd', name: mod[i].name };
      }
    }
    return { kind: 'unknown' };
  }

  return {
    PAYLOAD_OFF: PAYLOAD_OFF,
    deobfuscate: deobfuscate,
    obfuscate: obfuscate,
    crc32: crc32,
    sflChecksum: sflChecksum,
    rewriteTag: rewriteTag,
    repack: repack,
    runProg: runProg,
    b64ToBytes: b64ToBytes,
    toHex: toHex,
    sha256Hex: sha256Hex,
    classify: classify
  };
});
