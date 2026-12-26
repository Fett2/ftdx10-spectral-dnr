/* zip.js - minimal store-only ZIP writer for the browser patcher.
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
 * Only what the patcher needs: method 0 (stored), no encryption, names in
 * ASCII, and a fixed 1980-01-01 00:00:00 timestamp so the ZIP bytes are
 * the same for the same inputs (a fixed date is all the radio needs).
 * entries: [{name: "1_MAIN/file.SFL", data: Uint8Array}] in ZIP order.
 */
(function (root, factory) {
  'use strict';
  var Z = factory();
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = Z;
  } else {
    root.SFLZip = Z;
  }
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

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

  function crc32(bytes) {
    var c = 0xFFFFFFFF;
    for (var i = 0; i < bytes.length; i++) {
      c = CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
    }
    return (c ^ 0xFFFFFFFF) >>> 0;
  }

  function asciiBytes(s) {
    var u = new Uint8Array(s.length);
    for (var i = 0; i < s.length; i++) {
      var c = s.charCodeAt(i);
      if (c < 32 || c > 126) {
        throw new Error('only printable ASCII names are allowed: ' + s);
      }
      u[i] = c;
    }
    return u;
  }

  function u16(v) { return [v & 0xFF, (v >>> 8) & 0xFF]; }
  function u32(v) {
    return [v & 0xFF, (v >>> 8) & 0xFF, (v >>> 16) & 0xFF,
            (v >>> 24) & 0xFF];
  }

  /* DOS date/time: 1980-01-01 00:00:00 -> time 0x0000, date 0x0021 */
  var DOS_TIME = 0x0000;
  var DOS_DATE = 0x0021;

  /* External file attributes for every central-directory entry: the
     DOS Archive bit. The radio's firmware update screen skips files
     in the card's FTDX10 folder that do not have it (it shows
     "(No such file)"), and extraction programs copy this attribute to
     the extracted file. The "version made by" above is 20, so its
     host byte is 0 (FAT) and the low byte holds DOS attributes:
     0x20 = Archive. */
  var DOS_EXT_ATTRS = 0x00000020;

  function makeZip(entries) {
    var chunks = [];
    var central = [];
    var offset = 0;
    var i;

    function push(arr) { chunks.push(arr); }

    for (i = 0; i < entries.length; i++) {
      var name = asciiBytes(entries[i].name);
      var data = entries[i].data;
      var crc = crc32(data);
      var lh = new Uint8Array([].concat(
        u32(0x04034b50), u16(20), u16(0), u16(0),
        u16(DOS_TIME), u16(DOS_DATE),
        u32(crc), u32(data.length), u32(data.length),
        u16(name.length), u16(0)));
      push(lh);
      push(name);
      push(data);
      central.push({ name: name, crc: crc, size: data.length,
                     offset: offset, headerLen: lh.length + name.length });
      offset += lh.length + name.length + data.length;
    }

    var cdStart = offset;
    for (i = 0; i < central.length; i++) {
      var e = central[i];
      var ch = new Uint8Array([].concat(
        u32(0x02014b50), u16(20), u16(20), u16(0), u16(0),
        u16(DOS_TIME), u16(DOS_DATE),
        u32(e.crc), u32(e.size), u32(e.size),
        u16(e.name.length), u16(0), u16(0),
        u16(0), u16(0), u32(DOS_EXT_ATTRS), u32(e.offset)));
      push(ch);
      push(e.name);
      offset += ch.length + e.name.length;
    }

    var eocd = new Uint8Array([].concat(
      u32(0x06054b50), u16(0), u16(0),
      u16(central.length), u16(central.length),
      u32(offset - cdStart), u32(cdStart), u16(0)));
    push(eocd);
    offset += eocd.length;

    var out = new Uint8Array(offset), o = 0;
    for (i = 0; i < chunks.length; i++) {
      out.set(chunks[i], o);
      o += chunks[i].length;
    }
    return out;
  }

  return { makeZip: makeZip, crc32: crc32 };
});
