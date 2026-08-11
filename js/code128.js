/* Minimal Code 128 (subset B) SVG barcode generator.
 * Used for the printable command sheet so a normal 1D warehouse scanner can drive the app.
 * No dependencies. Usage: Code128.svg("CMD:DONE") -> "<svg …>…</svg>"
 */
(function () {
  "use strict";

  // Standard Code 128 module-width patterns, values 0–106.
  // Each entry is 6 digits (alternating bar/space widths); index 106 is the 7-digit stop pattern.
  var PATTERNS = [
    "212222", "222122", "222221", "121223", "121322", "131222", "122213", "122312",
    "132212", "221213", "221312", "231212", "112232", "122132", "122231", "113222",
    "123122", "123221", "223211", "221132", "221231", "213212", "223112", "312131",
    "311222", "321122", "321221", "312212", "322112", "322211", "212123", "212321",
    "232121", "111323", "131123", "131321", "112313", "132113", "132311", "211313",
    "231113", "231311", "112133", "112331", "132131", "113123", "113321", "133121",
    "313121", "211331", "231131", "213113", "213311", "213131", "311123", "311321",
    "331121", "312113", "312311", "332111", "314111", "221411", "431111", "111224",
    "111422", "121124", "121421", "141122", "141221", "112214", "112412", "122114",
    "122411", "142112", "142211", "241211", "221114", "413111", "241112", "134111",
    "111242", "121142", "121241", "114212", "124112", "124211", "411212", "421112",
    "421211", "212141", "214121", "412121", "111143", "111341", "131141", "114113",
    "114311", "411113", "411311", "113141", "114131", "311141", "411131", "211412",
    "211214", "211232", "2331112"
  ];
  var START_B = 104, STOP = 106;

  function encode(text) {
    // Code B values: ASCII 32–127 -> value = code - 32.
    var values = [START_B];
    for (var i = 0; i < text.length; i++) {
      var c = text.charCodeAt(i);
      if (c < 32 || c > 126) throw new Error("Code128B: unsupported char in " + JSON.stringify(text));
      values.push(c - 32);
    }
    var checksum = values[0];
    for (var j = 1; j < values.length; j++) checksum += values[j] * j;
    values.push(checksum % 103);
    values.push(STOP);
    return values;
  }

  function svg(text, opts) {
    opts = opts || {};
    var module = opts.module || 2;     // px per narrowest bar
    var height = opts.height || 60;
    var quiet = opts.quiet || 10 * module;

    var values = encode(text);
    var rects = [];
    var x = quiet;
    for (var v = 0; v < values.length; v++) {
      var pattern = PATTERNS[values[v]];
      for (var p = 0; p < pattern.length; p++) {
        var w = +pattern[p] * module;
        if (p % 2 === 0) rects.push('<rect x="' + x + '" y="0" width="' + w + '" height="' + height + '"/>');
        x += w;
      }
    }
    var totalW = x + quiet;
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ' + totalW + " " + height +
      '" preserveAspectRatio="xMidYMid meet" role="img" aria-label="' + text.replace(/"/g, "&quot;") +
      '"><g fill="#000">' + rects.join("") + "</g></svg>";
  }

  window.Code128 = { svg: svg };
})();
