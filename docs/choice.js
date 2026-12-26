/* choice.js - the choices a patch run is locked to.
 *
 * Part of the FTDX10 Spectral DNR browser patcher.
 * Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The visitor's only choice is version 1 or version 2. When "Patch and
 * check" runs, that choice and whether Yaesu's DISPLAY file was added are
 * frozen into one of these objects and used for the whole run and its
 * ZIP: the output list, the ZIP name and which README goes inside.
 * Changing anything afterwards cannot relabel a finished result.
 *
 * Version 2 includes the modified DISPLAY file when the visitor added
 * Yaesu's DISPLAY file, and leaves it out when they did not; the button
 * works without it. Version 1 never uses the DISPLAY file.
 */
(function (root, factory) {
  'use strict';
  var api = factory();
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = api;          /* Node tests */
  } else {
    root.SFLChoice = api;          /* browser */
  }
})(typeof self !== 'undefined' ? self : this, function () {
  'use strict';

  function makeChoice(version, haveDisplay) {
    var v = String(version) === '1' ? '1' : '2';
    var d = (v === '2') && !!haveDisplay;
    var ids, name, readme, roles;
    if (v === '1') {
      ids = ['main_v1', 'dsp'];
      name = 'FTDX10_Spectral_DNR_v1.zip';
      readme = 'readmeV1';
      roles = ['MAIN_V0115', 'DSP_V0120'];
    } else {
      ids = ['main_v2', 'dsp'];
      name = 'FTDX10_Spectral_DNR_v2.zip';
      readme = 'readmeV2';
      roles = ['MAIN_V0115', 'DSP_V0120'];
      if (d) { ids.push('display_v2'); }
    }
    return { version: v, includeDisplay: d,
             outputIds: ids, zipName: name, readmeKey: readme, roles: roles };
  }

  return { makeChoice: makeChoice };
});
