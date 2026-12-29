/* app.js - FTDX10 Spectral DNR browser patcher page logic.
 *
 * Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Reads Yaesu .SFL files locally, recognises them by SHA-256 (never by
 * name), runs the copy/insert patch programs (sfl.js), verifies every
 * rebuilt file against the pinned release SHA-256, and only then offers
 * one Download ZIP button that builds the archive and starts it in a
 * single click. No network use of any kind; file names are only ever
 * inserted into the page with textContent.
 *
 * The only choice is the version (1, 2 or 3). The version and whether
 * Yaesu's DISPLAY file was added are frozen into a choice snapshot
 * (choice.js) when Patch is pressed; the controls stay disabled while a
 * run is active, and a result from a superseded run is ignored, so a
 * finished result can never be relabelled. Adding or removing any file
 * clears the finished result and the status messages. Files are read
 * through one queue: while any file is still being read, Patch and
 * Remove stay disabled ("Reading files..."), so a run can never be
 * started from half-read input. Version 3 needs all three Yaesu files;
 * version 2 uses DISPLAY only if it was added; version 1 never uses it.
 */
(function () {
  'use strict';

  var DATA = window.SPECTRAL_DNR_PATCHES;
  var TEXTS = window.SFL_TEXTS;
  var enc = new TextEncoder();

  var $ = function (id) { return document.getElementById(id); };
  var fileInput = $('fileInput');
  var dropzone = $('dropzone');
  var fileList = $('fileList');
  var refuseList = $('refuseList');
  var patchBtn = $('patchBtn');
  var downloadBtn = $('downloadBtn');
  var statusBox = $('status');
  var zipStatus = $('zipStatus');
  var resultSection = $('resultSection');
  var resultBody = $('resultTable').getElementsByTagName('tbody')[0];
  var displayWarning = $('displayWarning');
  var v1note = $('v1note');
  var versionInputs = document.querySelectorAll('input[name="version"]');

  /* the three files this project reads, in display order */
  var FILE_ROLES = ['MAIN_V0115', 'DSP_V0120', 'DISPLAY_V0106'];

  /* inputs we hold: role -> {bytes: Uint8Array, sha: string, shown: string} */
  var loaded = {};
  var running = false;
  var dead = false;            /* fatal(): the page is permanently stopped */
  var runCounter = 0;          /* incremented by every started run */
  var lastChoice = null;       /* choice the shown results belong to */
  var lastResults = [];
  var readQueue = Promise.resolve();
  var readsActive = 0;         /* files selected but not read yet */
  var readError = null;        /* last failed read, shown when the queue drains */

  function fatal(msg) {
    statusBox.textContent = msg;
    statusBox.className = 'status error';
    patchBtn.disabled = true;
    fileInput.disabled = true;
    dead = true;
  }

  function selectedVersion() {
    for (var i = 0; i < versionInputs.length; i++) {
      if (versionInputs[i].checked) { return versionInputs[i].value; }
    }
    return '2';
  }

  function liveChoice() {
    return window.SFLChoice.makeChoice(selectedVersion(),
                                       !!loaded.DISPLAY_V0106);
  }

  function nameForRole(role) {
    for (var i = 0; i < DATA.inputs.length; i++) {
      if (DATA.inputs[i].role === role) { return DATA.inputs[i].name; }
    }
    return role;
  }

  /* One row per known file: its name once, plus what it is for in the
   * chosen version and whether it has been added (with a Remove
   * button). Rejected files are listed separately, with the reason. */
  function refreshFileList() {
    var v = selectedVersion();
    fileList.textContent = '';
    FILE_ROLES.forEach(function (role) {
      var li = document.createElement('li');
      var b = document.createElement('span');
      b.className = 'mono';
      b.textContent = nameForRole(role);
      li.appendChild(b);
      var state;
      if (role === 'DISPLAY_V0106' && v === '1') {
        state = loaded[role]
          ? ' - added, but version 1 does not use it (you can leave it in)'
          : ' - not used by version 1';
      } else if (role === 'DISPLAY_V0106' && v === '3') {
        state = loaded[role]
          ? ' - ready (version 3 needs all three files)'
          : ' - missing (version 3 needs all three files, DISPLAY too)';
      } else if (role === 'DISPLAY_V0106') {
        state = loaded[role]
          ? ' - ready (optional file, for the DNR LEVEL button)'
          : ' - optional, only needed to make the DNR LEVEL button ' +
            'visible';
      } else {
        state = loaded[role] ? ' - ready' : ' - missing';
      }
      li.appendChild(document.createTextNode(state));
      li.className = loaded[role] ? 'ok'
        : (role === 'DISPLAY_V0106' && v !== '3' ? 'optional' : 'missing');
      if (loaded[role]) {
        var btn = document.createElement('button');
        btn.type = 'button';
        btn.className = 'remove';
        btn.textContent = 'Remove';
        btn.disabled = running || readsActive > 0;
        btn.addEventListener('click', function () {
          if (running || readsActive > 0) { return; }
          delete loaded[role];
          invalidateResult();
          refreshUI();
        });
        li.appendChild(btn);
      }
      fileList.appendChild(li);
    });
  }

  /* Clearing the result also clears the status lines ("All files
   * match", "Download started: ..."), so no stale message outlives
   * the run it belongs to. */
  function invalidateResult() {
    resultSection.hidden = true;
    resultBody.textContent = '';
    downloadBtn.disabled = true;
    lastChoice = null;
    lastResults = [];
    zipStatus.textContent = '';
    zipStatus.className = 'status';
    if (!dead) {
      statusBox.textContent = '';
      statusBox.className = 'status';
    }
  }

  /* Version-dependent text blocks: every element that carries a
   * data-versions attribute ("1,2" or "3") is shown only when the chosen
   * version is in its list. This keeps each version's loading steps and
   * warnings apart, so nobody reads another version's instructions. */
  function refreshVersionText(v) {
    var blocks = document.querySelectorAll('[data-versions]');
    for (var i = 0; i < blocks.length; i++) {
      var list = blocks[i].getAttribute('data-versions').split(',');
      blocks[i].hidden = list.indexOf(v) < 0;
    }
  }

  function refreshUI() {
    for (var i = 0; i < versionInputs.length; i++) {
      versionInputs[i].disabled = running;
    }
    fileInput.disabled = running;
    patchBtn.disabled = running || readsActive > 0 ||
      !liveChoice().roles.every(function (r) { return !!loaded[r]; });
    displayWarning.hidden = (selectedVersion() !== '2');
    v1note.hidden = (selectedVersion() !== '2');
    refreshVersionText(selectedVersion());
    if (!dead && !running && readsActive > 0) {
      statusBox.textContent = 'Reading files...';
      statusBox.className = 'status';
    }
    refreshFileList();
  }

  function refuse(name, reason) {
    var li = document.createElement('li');
    li.className = 'bad';
    var b = document.createElement('span');
    b.className = 'mono';
    b.textContent = name;
    li.appendChild(b);
    li.appendChild(document.createTextNode(': ' + reason));
    refuseList.appendChild(li);
  }

  /* One selected file: hash it, classify by SHA-256, keep or refuse.
   * Adding a file always clears any finished result. */
  function handleFile(file) {
    return file.arrayBuffer().then(function (buf) {
      var bytes = new Uint8Array(buf);
      return SFL.sha256Hex(bytes).then(function (sha) {
        var shown = file.name;
        var info = SFL.classify(sha, DATA);
        if (info.kind === 'input') {
          loaded[info.role] = { bytes: bytes, sha: sha, shown: shown };
        } else if (info.kind === 'release') {
          refuse(shown, 'this is one of our finished files, already ' +
                 'modified - add the original Yaesu file instead');
        } else if (info.kind === 'sq9pd') {
          refuse(shown, 'this is SQ9PD\u2019s own modified file (' +
                 info.name + '), not one of Yaesu\u2019s originals - ' +
                 'version 3 patches Yaesu\u2019s original files and adds ' +
                 'SQ9PD\u2019s changes to them; add the original Yaesu ' +
                 'file instead');
        } else if (info.kind === 'unchanged') {
          refuse(shown, 'a Yaesu FTDX10 file this project does not change ' +
                 '(' + info.name + ') - not needed here');
        } else {
          refuse(shown, 'not a file we know: possibly another Yaesu ' +
                 'firmware version, a file modified by someone else, or a ' +
                 'damaged download. This patcher only works on the 202402 ' +
                 'release files it lists above.');
        }
        invalidateResult();
        refreshUI();
      });
    });
  }

  /* Files go through one queue; each new batch is the visitor's latest
   * attempt, so the refuse list starts empty again.
   * readsActive is counted synchronously here, inside the change/drop
   * event: Patch and Remove lock before any read can be interrupted
   * (a run must never start from half-read input).
   * A failed read is remembered and shown when the queue drains, and
   * always unlocks the page again. */
  function handleFiles(list) {
    if (running) { return; }
    refuseList.textContent = '';
    readError = null;
    Array.prototype.forEach.call(list, function (f) {
      readsActive++;
      readQueue = readQueue.then(function () {
        return handleFile(f).catch(function (e) {
          readError = 'Could not read a file (' + f.name + '): ' + e.message;
        }).then(function () {
          readsActive--;
          finishRead();
        });
      });
    });
    refreshUI();
  }

  function finishRead() {
    if (readsActive === 0 && !dead) {
      if (readError) {
        statusBox.textContent = readError;
        statusBox.className = 'status error';
        readError = null;
      } else {
        statusBox.textContent = '';
        statusBox.className = 'status';
      }
    }
    refreshUI();
  }

  /* ---- patching ---- */

  function buildOutput(out) {
    var entry = loaded[out.role];
    var P = SFL.deobfuscate(entry.bytes.subarray(SFL.PAYLOAD_OFF));
    var newPayload = SFL.runProg(out.prog, P);
    var rebuilt = SFL.repack(entry.bytes, newPayload);
    return SFL.sha256Hex(rebuilt).then(function (sha) {
      if (sha !== out.sha256) {
        throw new Error(out.file + ': the result does not match the ' +
                        'release SHA-256 (got ' + sha + ')');
      }
      if (rebuilt.length !== out.size) {
        throw new Error(out.file + ': the result has the wrong size');
      }
      return { file: out.file, folder: out.folder, sha: sha, bytes: rebuilt };
    });
  }

  function patchAll() {
    if (running || readsActive > 0) { return; }
    /* Freeze the choices NOW; the rest of this run, and the ZIP, use
     * only this snapshot (choice.js), never the live controls. */
    var choice = liveChoice();
    var missing = choice.roles.filter(function (r) { return !loaded[r]; });
    if (missing.length) {
      statusBox.textContent = 'Add ' + missing.map(nameForRole).join(
        ', ') + ' first.';
      statusBox.className = 'status error';
      return;
    }
    var outs = DATA.outputs.filter(function (o) {
      return choice.outputIds.indexOf(o.id) >= 0;
    });
    var runId = ++runCounter;
    invalidateResult();
    running = true;
    refreshUI();
    statusBox.className = 'status';
    statusBox.textContent = 'Patching...';
    var chain = Promise.resolve();
    var results = [];
    outs.forEach(function (out) {
      chain = chain.then(function () {
        if (runId !== runCounter) { return undefined; }   /* stale run */
        return buildOutput(out).then(function (r) {
          results.push(r);
        });
      });
    });
    chain.then(function () {
      if (runId !== runCounter) { return; }  /* a newer run owns the UI */
      statusBox.textContent = 'All files match the release SHA-256.';
      lastChoice = choice;
      lastResults = results;
      showResults(results);
    }).catch(function (e) {
      if (runId !== runCounter) { return; }
      statusBox.textContent = 'Error: ' + e.message +
        ' - nothing is offered for download.';
      statusBox.className = 'status error';
      resultSection.hidden = true;
      lastChoice = null;
      lastResults = [];
    }).then(function () {
      if (runId !== runCounter) { return; }
      running = false;
      refreshUI();
    });
  }

  function showResults(results) {
    resultBody.textContent = '';
    results.forEach(function (r) {
      var tr = document.createElement('tr');
      var td1 = document.createElement('td');
      td1.textContent = r.folder + '/' + r.file;
      var td2 = document.createElement('td');
      td2.className = 'sha';
      td2.textContent = r.sha;
      var td3 = document.createElement('td');
      td3.className = 'check-ok';
      td3.textContent = 'matches release';
      tr.appendChild(td1);
      tr.appendChild(td2);
      tr.appendChild(td3);
      resultBody.appendChild(tr);
    });
    resultSection.hidden = false;
    downloadBtn.disabled = false;   /* offered only when everything matched */
  }

  /* ---- Download ZIP: one click builds the archive and starts it ----
   * Only reachable after every file matched its SHA-256 (the button
   * lives in the result section and is enabled only there). Uses the
   * frozen lastChoice/lastResults. Clicking again re-builds and starts
   * again. Object URLs are kept (never revoked early), so a slow
   * browser never loses a file it is still fetching. */
  function downloadZip() {
    if (!lastChoice || !lastResults.length || downloadBtn.disabled) {
      return;
    }
    var choice = lastChoice;
    downloadBtn.disabled = true;
    var oldText = downloadBtn.textContent;
    downloadBtn.textContent = 'Building ' + choice.zipName + '...';
    try {
      var entries = [];
      var sums = [];
      lastResults.slice().sort(function (a, b) {
        var pa = a.folder + '/' + a.file, pb = b.folder + '/' + b.file;
        return pa < pb ? -1 : (pa > pb ? 1 : 0);
      }).forEach(function (r) {
        var path = r.folder + '/' + r.file;
        entries.push({ name: path, data: r.bytes });
        sums.push(r.sha + '  ' + path);
      });
      entries.push({ name: 'SHA256SUMS.txt',
                     data: enc.encode(sums.join('\n') + '\n') });
      entries.push({ name: 'README.txt',
                     data: enc.encode(TEXTS[choice.readmeKey]) });
      entries.push({ name: 'LICENSE.txt', data: enc.encode(TEXTS.licenseText) });
      var zip = SFLZip.makeZip(entries);
      var url = URL.createObjectURL(
        new Blob([zip], { type: 'application/zip' }));
      var a = document.createElement('a');
      a.href = url;
      a.download = choice.zipName;
      a.style.display = 'none';
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      /* message right under the button the visitor is looking at,
       * sized in MB */
      var mb = (zip.length / (1024 * 1024)).toFixed(1);
      zipStatus.textContent = 'Download started: ' + choice.zipName +
        ' (' + mb + ' MB). Extract it and copy the .SFL files to the ' +
        'FTDX10 folder on your card' +
        (choice.version === '3'
          ? ' - load everything in ONE update: MAIN, DISPLAY and the DSP ' +
            'file (leave the DSP file out if you already run DSP ' +
            'V01-52), and tick every file. If the radio says (No such ' +
            'file), see the loading part of README.txt.'
          : ' one at a time.');
      zipStatus.className = 'status ok';
    } catch (e) {
      zipStatus.textContent = 'Error building the ZIP: ' + e.message;
      zipStatus.className = 'status error';
    }
    downloadBtn.textContent = oldText;
    downloadBtn.disabled = false;
  }

  /* ---- wiring ---- */

  fileInput.addEventListener('change', function () {
    handleFiles(fileInput.files);
    fileInput.value = '';
  });

  ['dragenter', 'dragover'].forEach(function (ev) {
    dropzone.addEventListener(ev, function (e) {
      e.preventDefault();
      dropzone.classList.add('hover');
    });
  });
  ['dragleave', 'drop'].forEach(function (ev) {
    dropzone.addEventListener(ev, function () {
      dropzone.classList.remove('hover');
    });
  });
  dropzone.addEventListener('drop', function (e) {
    e.preventDefault();
    if (e.dataTransfer && e.dataTransfer.files) {
      handleFiles(e.dataTransfer.files);
    }
  });
  /* A file dropped anywhere else on the page would be opened (or
   * navigate) by the browser; block the default everywhere. */
  document.addEventListener('dragover', function (e) { e.preventDefault(); });
  document.addEventListener('drop', function (e) { e.preventDefault(); });
  dropzone.addEventListener('keydown', function (e) {
    if (e.key === 'Enter' || e.key === ' ') {
      e.preventDefault();
      fileInput.click();
    }
  });

  function onChoiceChange() {
    if (running) { return; }
    invalidateResult();
    refreshUI();
  }
  versionInputs.forEach(function (r) { r.addEventListener('change', onChoiceChange); });

  patchBtn.addEventListener('click', patchAll);
  downloadBtn.addEventListener('click', downloadZip);

  /* ---- start ---- */
  if (!window.crypto || !window.crypto.subtle) {
    fatal('This page needs the browser crypto.subtle API for SHA-256. ' +
          'It is unavailable here (it requires a secure context: https or ' +
          'localhost). The patcher will not run without it, and there is ' +
          'no fallback.');
  } else {
    $('dataVersion').textContent = DATA.dataVersion;
    refreshUI();
  }
})();
