/* Distinct audio cues so the operator never has to look at the screen mid-scan.
 *  ok        — short high blip           (item accepted)
 *  dup       — two mid blips             (already scanned this label)
 *  err       — long low buzz             (WRONG ORDER in this container / bad scan)
 *  complete  — rising two-tone           (order complete / all items verified)
 */
(function () {
  "use strict";

  var ctx = null;
  function ensureCtx() {
    if (!ctx) {
      var AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return null;
      ctx = new AC();
    }
    if (ctx.state === "suspended") ctx.resume();
    return ctx;
  }

  function tone(freq, startMs, durMs, type, gain) {
    var c = ensureCtx();
    if (!c) return;
    var osc = c.createOscillator();
    var g = c.createGain();
    osc.type = type || "square";
    osc.frequency.value = freq;
    g.gain.value = gain || 0.08;
    osc.connect(g).connect(c.destination);
    var t0 = c.currentTime + startMs / 1000;
    var t1 = t0 + durMs / 1000;
    g.gain.setValueAtTime(g.gain.value, t0);
    g.gain.exponentialRampToValueAtTime(0.001, t1);
    osc.start(t0);
    osc.stop(t1 + 0.02);
  }

  var enabled = true;

  window.Beep = {
    setEnabled: function (on) { enabled = !!on; },
    ok: function () { if (enabled) tone(1046, 0, 70); },
    dup: function () { if (enabled) { tone(523, 0, 80); tone(523, 130, 80); } },
    err: function () { if (enabled) tone(196, 0, 350, "sawtooth", 0.1); },
    complete: function () { if (enabled) { tone(784, 0, 90); tone(1175, 110, 140); } }
  };
})();
