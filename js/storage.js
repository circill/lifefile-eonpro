/* localStorage persistence for Rx Ship Station.
 * Everything is namespaced under "rxship." so a reset can clear cleanly.
 */
(function () {
  "use strict";

  var NS = "rxship.";

  function read(key, fallback) {
    try {
      var raw = localStorage.getItem(NS + key);
      return raw === null ? fallback : JSON.parse(raw);
    } catch (e) {
      return fallback;
    }
  }

  function write(key, value) {
    try {
      localStorage.setItem(NS + key, JSON.stringify(value));
    } catch (e) {
      /* storage full/unavailable — app keeps working in-memory */
    }
  }

  function resetAll() {
    var doomed = [];
    for (var i = 0; i < localStorage.length; i++) {
      var k = localStorage.key(i);
      if (k && k.indexOf(NS) === 0) doomed.push(k);
    }
    doomed.forEach(function (k) { localStorage.removeItem(k); });
  }

  window.Store = {
    settings: function () {
      return read("settings", {
        originZip: "",
        orderRegex: "^(\\d+)",
        skipWeekends: true,
        sounds: true
      });
    },
    saveSettings: function (s) { write("settings", s); },

    log: function () { return read("log", []); },
    saveLog: function (l) { write("log", l); },

    zip2day: function () { return read("zip2day", {}); }, // { "331": {addedAt, note} }
    saveZip2day: function (z) { write("zip2day", z); },

    active: function () { return read("active", null); },
    saveActive: function (o) { write("active", o); },

    resetAll: resetAll
  };
})();
