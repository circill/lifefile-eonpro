/* Rx Ship Station — main app.
 * Scanner-driven companion for the LifeFile + EONPro shipping workflow.
 * The barcode scanner types like a keyboard; the scan box below captures it.
 */
(function () {
  "use strict";

  /* ------------------------------------------------------------------ *
   * Order types & checklists
   * ------------------------------------------------------------------ */

  // OpenLoop and SIPAMed ship exactly the same way; they differ only in how
  // you identify them on the bench (Rx Pros name vs ondansetron in the Rx).
  var SIPAMED_STEPS = [
    { t: "Scan all Rx items in the container", hint: "Auto-checks when the expected count is met." },
    { t: "EONPro photo capture: paste order # → take photo", hint: "Order # is already on your clipboard — just Ctrl+V. Lay the items in front of the camera first." },
    { t: "Create label — package: <b>fedex-pak</b> · ship date: <b class='js-shipdate'></b>", hint: "Service: overnight, unless the Service Advisor says FedEx 2-Day for this ZIP." },
    { t: "Print label" },
    { t: "EONPro: switch clinic to <b>SIPAMed</b>", hint: "EONPro only holds one clinic at a time — switch off WellMedr before matching." },
    { t: "Match/store: upload photo + select the label's <b>tracking #</b>", hint: "Switch the clinic back to WellMedr when done if your next order needs it." }
  ];

  var ORDER_TYPES = {
    fedex: {
      label: "FedEx Priority",
      steps: [
        { t: "Scan all Rx items in the container", hint: "Auto-checks when the expected count is met." },
        { t: "Lay items in front of camera · EONPro photo capture: paste order # → take photo", hint: "Order # is already on your clipboard — just Ctrl+V." },
        { t: "Create label — package: <b>fedex-pak</b> · ship date: <b class='js-shipdate'></b>", hint: "Service: overnight, unless the Service Advisor says FedEx 2-Day for this ZIP." },
        { t: "Print label" },
        { t: "EONPro: upload photo to match the tracking #" }
      ]
    },
    openloop: { label: "OpenLoop (Rx Pros)", steps: SIPAMED_STEPS },
    sipamed:  { label: "SIPAMed (ondansetron)", steps: SIPAMED_STEPS },
    pp: {
      label: "Provider Pickup",
      steps: [
        { t: "Will-call: scan all Rx items", hint: "Pass 1 — builds the item list below." },
        { t: "Provider Pickup: re-scan every item", hint: "Pass 2 — hit “Start pickup pass”, the app verifies each label and catches anything missed. Auto-checks when all items are verified." },
        { t: "EONPro photo capture: paste order #", hint: "Order # is already on your clipboard." },
        { t: "EONPro (2nd tab): search patient → confirm <b>DOB + email</b>" },
        { t: "Print FedEx Label → match prescription → print", hint: "Overnight error? Switch service to FedEx 2-Day, keep package type." },
        { t: "Take photo of the printed label — done" }
      ]
    }
  };

  /* ------------------------------------------------------------------ *
   * State
   * ------------------------------------------------------------------ */

  var settings = Store.settings();
  var log = Store.log();
  var zip2day = Store.zip2day();
  var active = Store.active(); // { id, items:[{code,at,verified}], type, pass2, expected, destZip, steps:[bool], startedAt }

  Beep.setEnabled(settings.sounds);

  var $ = function (sel) { return document.querySelector(sel); };
  var $$ = function (sel) { return Array.prototype.slice.call(document.querySelectorAll(sel)); };

  /* ------------------------------------------------------------------ *
   * Helpers
   * ------------------------------------------------------------------ */

  function orderRegex() {
    try { return new RegExp(settings.orderRegex); }
    catch (e) { return /^(\d+)/; }
  }

  function parseOrderId(code) {
    var m = code.match(orderRegex());
    if (m) return m[1] !== undefined ? m[1] : m[0];
    return code; // no match: the whole barcode is its own group
  }

  function nextShipDate() {
    var d = new Date();
    d.setDate(d.getDate() + 1);
    if (settings.skipWeekends) {
      while (d.getDay() === 0 || d.getDay() === 6) d.setDate(d.getDate() + 1);
    }
    return d;
  }

  function fmtDate(d) {
    return (d.getMonth() + 1 + "").padStart(2, "0") + "/" + (d.getDate() + "").padStart(2, "0") + "/" + d.getFullYear();
  }

  function fmtTime(ts) {
    var d = new Date(ts);
    return d.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
  }

  function fmtDur(ms) {
    var s = Math.round(ms / 1000);
    if (s < 60) return s + "s";
    return Math.floor(s / 60) + "m " + (s % 60) + "s";
  }

  function todayKey(ts) {
    var d = ts ? new Date(ts) : new Date();
    return d.getFullYear() + "-" + (d.getMonth() + 1) + "-" + d.getDate();
  }

  function zip3(zip) {
    var m = (zip || "").match(/\d{3}/);
    return m ? m[0] : null;
  }

  function toast(msg, isErr) {
    var el = $("#toast");
    el.textContent = msg;
    el.className = "toast show" + (isErr ? " err" : "");
    clearTimeout(toast._t);
    toast._t = setTimeout(function () { el.className = "toast"; }, 2200);
  }

  function copyText(text) {
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(flashCopied, function () { legacyCopy(text); });
    } else {
      legacyCopy(text);
    }
  }
  function legacyCopy(text) {
    var ta = document.createElement("textarea");
    ta.value = text;
    ta.style.position = "fixed";
    ta.style.opacity = "0";
    document.body.appendChild(ta);
    ta.select();
    try { document.execCommand("copy"); flashCopied(); } catch (e) { /* ignore */ }
    document.body.removeChild(ta);
  }
  function flashCopied() {
    var el = $("#copied-flash");
    el.classList.add("show");
    clearTimeout(flashCopied._t);
    flashCopied._t = setTimeout(function () { el.classList.remove("show"); }, 1500);
  }

  function saveActive() { Store.saveActive(active); }

  /* ------------------------------------------------------------------ *
   * Scan handling
   * ------------------------------------------------------------------ */

  function handleScan(raw) {
    var code = raw.trim();
    if (!code) return;

    if (/^CMD:/i.test(code)) { handleCommand(code.slice(4).toUpperCase()); return; }

    var orderId = parseOrderId(code);

    if (!active) {
      active = {
        id: orderId,
        items: [],
        type: null,
        pass2: false,
        expected: null,
        destZip: null,
        steps: [],
        startedAt: Date.now()
      };
      addItem(code);
      copyText(orderId);
      feedback("ok", "New order " + orderId + " — order # copied. Pick the type, keep scanning items.");
      Beep.ok();
      render();
      return;
    }

    if (orderId !== active.id) {
      Beep.err();
      feedback("err", "⚠ WRONG ORDER — " + code + " belongs to order " + orderId + ", active order is " + active.id + ". Check the container!");
      render();
      return;
    }

    if (active.pass2) {
      var item = findItem(code);
      if (!item) {
        Beep.err();
        feedback("err", "⚠ Item " + code + " was NOT scanned in will-call (pass 1). Investigate before pickup.");
      } else if (item.verified) {
        Beep.dup();
        feedback("warn", "Already verified: " + code);
      } else {
        item.verified = true;
        Beep.ok();
        var left = active.items.filter(function (i) { return !i.verified; }).length;
        if (left === 0) {
          Beep.complete();
          setStepDone(1);
          feedback("ok", "All " + active.items.length + " items verified for pickup ✓");
        } else {
          feedback("ok", "Verified " + code + " — " + left + " to go.");
        }
      }
      saveActive();
      render();
      return;
    }

    if (findItem(code)) {
      Beep.dup();
      feedback("warn", "Duplicate — " + code + " already scanned.");
      render();
      return;
    }

    addItem(code);
    Beep.ok();
    if (active.expected && active.items.length >= active.expected) {
      Beep.complete();
      setStepDone(0);
      copyText(active.id);
      feedback("ok", "All " + active.expected + " items scanned ✓ — order # re-copied for EONPro.");
    } else {
      feedback("ok", "Item " + active.items.length + (active.expected ? " of " + active.expected : "") + " — " + code);
    }
    render();
  }

  function addItem(code) {
    active.items.push({ code: code, at: Date.now(), verified: false });
    saveActive();
  }

  function findItem(code) {
    for (var i = 0; i < active.items.length; i++) {
      if (active.items[i].code === code) return active.items[i];
    }
    return null;
  }

  function feedback(cls, msg) {
    var el = $("#scan-feedback");
    el.className = "scan-feedback " + cls;
    el.textContent = msg;
  }

  /* ------------------------------------------------------------------ *
   * Commands (scannable or clickable)
   * ------------------------------------------------------------------ */

  var COMMANDS = [
    { cmd: "FEDEX",    name: "Type: FedEx Priority",  desc: "Red text says FEDEX PRIORITY", fn: function () { setType("fedex"); } },
    { cmd: "OPENLOOP", name: "Type: OpenLoop",        desc: "Name on order: Rx Pros", fn: function () { setType("openloop"); } },
    { cmd: "SIPAMED",  name: "Type: SIPAMed",         desc: "Ondansetron in the prescription", fn: function () { setType("sipamed"); } },
    { cmd: "PP",       name: "Type: Provider Pickup", desc: "Red text says PROVIDER PICK UP", fn: function () { setType("pp"); } },
    { cmd: "PASS2",    name: "Start pickup pass",     desc: "PP only: begin re-scan verification", fn: startPass2 },
    { cmd: "NEXT",     name: "Check off next step",   desc: "Marks the current checklist step done", fn: checkNextStep },
    { cmd: "COPY",     name: "Copy order #",          desc: "Puts the order # back on the clipboard", fn: function () { if (active) { copyText(active.id); toast("Order # copied"); } } },
    { cmd: "2DAY",     name: "Remember as 2-Day",     desc: "FedEx rejected overnight for this ZIP", fn: mark2day },
    { cmd: "UNDO",     name: "Undo last scan",        desc: "Removes the most recent item scan", fn: undoScan },
    { cmd: "DONE",     name: "Complete order",        desc: "Logs the order and clears the bench", fn: completeOrder },
    { cmd: "CANCEL",   name: "Discard order",         desc: "Drops the active order without logging", fn: discardOrder }
  ];

  function handleCommand(cmd) {
    for (var i = 0; i < COMMANDS.length; i++) {
      if (COMMANDS[i].cmd === cmd) { COMMANDS[i].fn(); return; }
    }
    Beep.err();
    toast("Unknown command: " + cmd, true);
  }

  function setType(type) {
    if (!active) { toast("Scan an order first", true); return; }
    active.type = type;
    active.steps = ORDER_TYPES[type].steps.map(function () { return false; });
    // Anything already fully scanned counts for step 1.
    if (active.expected && active.items.length >= active.expected) active.steps[0] = true;
    saveActive();
    Beep.ok();
    render();
  }

  function startPass2() {
    if (!active || active.type !== "pp") { toast("Pickup pass is for Provider Pickup orders", true); return; }
    if (!active.items.length) { toast("Scan the will-call items first", true); return; }
    active.pass2 = true;
    setStepDone(0);
    saveActive();
    Beep.ok();
    feedback("ok", "Pickup pass started — re-scan every item.");
    render();
  }

  function checkNextStep() {
    if (!active || !active.steps.length) { toast("Pick an order type first", true); return; }
    for (var i = 0; i < active.steps.length; i++) {
      if (!active.steps[i]) { active.steps[i] = true; break; }
    }
    saveActive();
    Beep.ok();
    render();
  }

  function setStepDone(idx) {
    if (active && active.steps.length > idx) { active.steps[idx] = true; saveActive(); }
  }

  function undoScan() {
    if (!active || !active.items.length) { toast("Nothing to undo", true); return; }
    if (active.pass2) {
      // Un-verify the most recently verified item.
      var latest = null;
      active.items.forEach(function (i) { if (i.verified && (!latest || i.at > latest.at)) latest = i; });
      if (latest) { latest.verified = false; toast("Un-verified " + latest.code); }
    } else {
      var dropped = active.items.pop();
      toast("Removed " + dropped.code);
    }
    saveActive();
    render();
  }

  function discardOrder() {
    if (!active) return;
    active = null;
    saveActive();
    feedback("", "Order discarded. Ready for the next container.");
    render();
  }

  function completeOrder() {
    if (!active) { toast("No active order", true); return; }
    var entry = {
      id: active.id,
      type: active.type || "fedex",
      items: active.items.length,
      destZip: active.destZip || "",
      service: active.destZip && zip2day[zip3(active.destZip)] ? "2-Day" : "Overnight",
      startedAt: active.startedAt,
      completedAt: Date.now()
    };
    log.push(entry);
    Store.saveLog(log);
    active = null;
    saveActive();
    Beep.complete();
    feedback("ok", "Order " + entry.id + " logged ✓ (" + fmtDur(entry.completedAt - entry.startedAt) + "). Next container!");
    render();
  }

  /* ------------------------------------------------------------------ *
   * Service advisor
   * ------------------------------------------------------------------ */

  function checkZip() {
    var zip = $("#zip-input").value.trim();
    var el = $("#advisor-verdict");
    var z3 = zip3(zip);
    if (!z3) {
      el.className = "advisor-verdict";
      el.textContent = "Enter a 5-digit destination ZIP.";
      return;
    }
    if (active) { active.destZip = zip; saveActive(); }
    if (zip2day[z3]) {
      el.className = "advisor-verdict warn";
      el.innerHTML = "Use <b>FedEx 2-Day</b> — overnight was rejected before for the " + z3 + "xx area (" +
        new Date(zip2day[z3].addedAt).toLocaleDateString() + "). Package type stays fedex-pak.";
      Beep.dup();
    } else {
      el.className = "advisor-verdict ok";
      el.innerHTML = "<b>Overnight</b> — no rejection on record for " + z3 + "xx. If FedEx errors, hit “remember as 2-Day” below.";
    }
  }

  function mark2day() {
    var zip = (active && active.destZip) || $("#zip-input").value.trim();
    var z3 = zip3(zip);
    if (!z3) { toast("Enter the destination ZIP first", true); return; }
    zip2day[z3] = { addedAt: Date.now(), zip: zip };
    Store.saveZip2day(zip2day);
    toast("Remembered: " + z3 + "xx → FedEx 2-Day");
    checkZip();
    renderZipList();
    renderPills();
  }

  /* ------------------------------------------------------------------ *
   * Rendering
   * ------------------------------------------------------------------ */

  function render() {
    renderPills();
    renderOrder();
    renderRecent();
    renderLog();
  }

  function renderPills() {
    $("#pill-today").textContent = new Date().toLocaleDateString([], { weekday: "short", month: "short", day: "numeric" });
    $("#pill-shipdate").textContent = "Ship date: " + fmtDate(nextShipDate());
    $("#advisor-shipdate").textContent = fmtDate(nextShipDate());
    $("#zip2day-count").textContent = Object.keys(zip2day).length;

    var today = log.filter(function (e) { return todayKey(e.completedAt) === todayKey(); });
    $("#pill-count").textContent = today.length + " shipped today";
    if (today.length >= 2) {
      var first = Math.min.apply(null, today.map(function (e) { return e.startedAt; }));
      var hours = (Date.now() - first) / 3600000;
      $("#pill-rate").textContent = (today.length / Math.max(hours, 0.1)).toFixed(1) + " / hr";
    } else {
      $("#pill-rate").textContent = "— / hr";
    }
  }

  function renderOrder() {
    var card = $("#order-card");
    var idle = $("#idle-card");
    if (!active) {
      card.hidden = true;
      idle.hidden = false;
      return;
    }
    card.hidden = false;
    idle.hidden = true;

    $("#order-number").textContent = active.id;

    $$(".type-btn").forEach(function (b) {
      b.classList.toggle("selected", b.dataset.type === active.type);
    });

    // Expected-count buttons 1–8
    var exp = $("#expected-buttons");
    exp.innerHTML = "";
    for (var n = 1; n <= 8; n++) {
      (function (n) {
        var b = document.createElement("button");
        b.className = "btn-tiny" + (active.expected === n ? " selected" : "");
        b.textContent = n;
        b.onclick = function () {
          active.expected = active.expected === n ? null : n;
          if (active.expected && active.items.length >= active.expected) setStepDone(0);
          saveActive();
          render();
        };
        exp.appendChild(b);
      })(n);
    }
    $("#item-count").textContent = active.items.length;
    $("#item-expected").textContent = active.expected ? " / " + active.expected : "";

    var list = $("#item-list");
    list.innerHTML = "";
    active.items.forEach(function (i) {
      var li = document.createElement("li");
      if (i.verified) li.className = "verified";
      li.innerHTML = "<span>" + i.code + "</span>" +
        (active.pass2 ? "<span class='check'>" + (i.verified ? "✓ verified" : "· awaiting") + "</span>"
                      : "<span class='rt'>" + fmtTime(i.at) + "</span>");
      list.appendChild(li);
    });

    var banner = $("#pass2-banner");
    banner.hidden = !active.pass2;
    if (active.pass2) {
      var vc = active.items.filter(function (i) { return i.verified; }).length;
      $("#pass2-progress").textContent = vc + " / " + active.items.length + " verified";
    }

    // Checklist
    var cl = $("#checklist");
    cl.innerHTML = "";
    if (active.type) {
      $("#checklist-type-label").textContent = ORDER_TYPES[active.type].label;
      var firstOpen = active.steps.indexOf(false);
      ORDER_TYPES[active.type].steps.forEach(function (step, idx) {
        var li = document.createElement("li");
        li.className = (active.steps[idx] ? "done" : "") + (idx === firstOpen ? " current" : "");
        li.innerHTML = "<div>" + step.t + (step.hint ? "<span class='hint'>" + step.hint + "</span>" : "") + "</div>";
        li.onclick = function () {
          active.steps[idx] = !active.steps[idx];
          saveActive();
          render();
        };
        cl.appendChild(li);
      });
      // Fill in the live ship date inside checklist text
      $$(".js-shipdate").forEach(function (el) { el.textContent = fmtDate(nextShipDate()); });
    } else {
      $("#checklist-type-label").textContent = "pick a type above";
    }

    $("#btn-pass2").hidden = !(active.type === "pp" && !active.pass2);
  }

  function renderRecent() {
    var ul = $("#recent-list");
    ul.innerHTML = "";
    log.slice(-8).reverse().forEach(function (e) {
      var li = document.createElement("li");
      li.innerHTML = "<span><span class='type-badge " + e.type + "'>" + shortType(e.type) + "</span> " + e.id + "</span>" +
        "<span class='rt'>" + e.items + " item" + (e.items === 1 ? "" : "s") + " · " + fmtTime(e.completedAt) + "</span>";
      ul.appendChild(li);
    });
    if (!log.length) ul.innerHTML = "<li><span class='rt'>Nothing shipped yet today.</span></li>";
  }

  function shortType(t) {
    return { fedex: "FDX", openloop: "OL", sipamed: "SIPA", pp: "PP" }[t] || t;
  }

  function renderLog() {
    var body = $("#log-body");
    body.innerHTML = "";
    log.slice().reverse().forEach(function (e) {
      var tr = document.createElement("tr");
      tr.innerHTML =
        "<td>" + new Date(e.completedAt).toLocaleString() + "</td>" +
        "<td><b>" + e.id + "</b></td>" +
        "<td><span class='type-badge " + e.type + "'>" + (ORDER_TYPES[e.type] ? ORDER_TYPES[e.type].label : e.type) + "</span></td>" +
        "<td>" + e.items + "</td>" +
        "<td>" + e.service + "</td>" +
        "<td>" + (e.destZip || "—") + "</td>" +
        "<td>" + fmtDur(e.completedAt - e.startedAt) + "</td>";
      body.appendChild(tr);
    });

    // Stats
    var today = log.filter(function (e) { return todayKey(e.completedAt) === todayKey(); });
    var stats = $("#stats-row");
    var avg = today.length
      ? today.reduce(function (a, e) { return a + (e.completedAt - e.startedAt); }, 0) / today.length
      : 0;
    var itemsToday = today.reduce(function (a, e) { return a + e.items; }, 0);
    stats.innerHTML =
      stat(today.length, "orders today") +
      stat(itemsToday, "items today") +
      stat(today.length ? fmtDur(avg) : "—", "avg handle time") +
      stat(log.length, "orders all-time");
  }

  function stat(v, label) {
    return "<div class='stat'><b>" + v + "</b><span>" + label + "</span></div>";
  }

  function renderZipList() {
    var ul = $("#zip2day-list");
    ul.innerHTML = "";
    var keys = Object.keys(zip2day).sort();
    if (!keys.length) ul.innerHTML = "<li><span class='muted'>None learned yet.</span></li>";
    keys.forEach(function (z3k) {
      var li = document.createElement("li");
      li.innerHTML = "<span><b>" + z3k + "xx</b> → FedEx 2-Day <span class='muted'>(since " +
        new Date(zip2day[z3k].addedAt).toLocaleDateString() + ")</span></span>";
      var rm = document.createElement("button");
      rm.className = "btn btn-small btn-danger-ghost";
      rm.textContent = "forget";
      rm.onclick = function () {
        delete zip2day[z3k];
        Store.saveZip2day(zip2day);
        renderZipList();
        renderPills();
      };
      li.appendChild(rm);
      ul.appendChild(li);
    });
  }

  function renderCommandSheet() {
    var grid = $("#command-grid");
    grid.innerHTML = "";
    COMMANDS.forEach(function (c) {
      var cell = document.createElement("div");
      cell.className = "command-cell";
      cell.innerHTML = Code128.svg("CMD:" + c.cmd) +
        "<div class='cmd-name'>" + c.name + "</div>" +
        "<div class='cmd-desc'>" + c.desc + "</div>";
      grid.appendChild(cell);
    });
  }

  /* ------------------------------------------------------------------ *
   * CSV export
   * ------------------------------------------------------------------ */

  function exportCsv() {
    var rows = [["completed_at", "order_id", "type", "items", "service", "dest_zip", "handle_seconds"]];
    log.forEach(function (e) {
      rows.push([
        new Date(e.completedAt).toISOString(),
        e.id,
        e.type,
        e.items,
        e.service,
        e.destZip || "",
        Math.round((e.completedAt - e.startedAt) / 1000)
      ]);
    });
    var csv = rows.map(function (r) {
      return r.map(function (v) { return '"' + String(v).replace(/"/g, '""') + '"'; }).join(",");
    }).join("\n");
    var blob = new Blob([csv], { type: "text/csv" });
    var a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = "rx-shipments-" + todayKey() + ".csv";
    a.click();
    URL.revokeObjectURL(a.href);
  }

  /* ------------------------------------------------------------------ *
   * Settings
   * ------------------------------------------------------------------ */

  function bindSettings() {
    $("#set-origin-zip").value = settings.originZip;
    $("#set-order-regex").value = settings.orderRegex;
    $("#set-skip-weekends").checked = settings.skipWeekends;
    $("#set-sounds").checked = settings.sounds;

    $("#set-origin-zip").addEventListener("change", function () {
      settings.originZip = this.value.trim();
      Store.saveSettings(settings);
    });
    $("#set-order-regex").addEventListener("change", function () {
      try {
        new RegExp(this.value);
        settings.orderRegex = this.value;
        Store.saveSettings(settings);
        toast("Pattern saved");
      } catch (e) {
        toast("Invalid regex — not saved", true);
      }
      testRegex();
    });
    $("#set-regex-test").addEventListener("input", testRegex);
    $("#set-skip-weekends").addEventListener("change", function () {
      settings.skipWeekends = this.checked;
      Store.saveSettings(settings);
      renderPills();
      renderOrder();
    });
    $("#set-sounds").addEventListener("change", function () {
      settings.sounds = this.checked;
      Beep.setEnabled(this.checked);
      Store.saveSettings(settings);
    });
    $("#btn-reset-all").addEventListener("click", function () {
      if (confirm("Reset ALL app data — log, learned ZIPs, settings, active order?")) {
        Store.resetAll();
        location.reload();
      }
    });
  }

  function testRegex() {
    var sample = $("#set-regex-test").value;
    var out = $("#set-regex-result");
    if (!sample) { out.textContent = ""; return; }
    out.textContent = "→ order # " + parseOrderId(sample);
  }

  /* ------------------------------------------------------------------ *
   * Wiring
   * ------------------------------------------------------------------ */

  function bindUi() {
    var scan = $("#scan-input");
    scan.addEventListener("keydown", function (e) {
      if (e.key === "Enter") {
        handleScan(scan.value);
        scan.value = "";
      }
    });

    // Keep the scan box focused whenever the Ship tab is up and nothing else is in use.
    setInterval(function () {
      var shipVisible = $("#view-ship").classList.contains("active");
      var activeEl = document.activeElement;
      var busy = activeEl && (activeEl.tagName === "INPUT" || activeEl.tagName === "TEXTAREA") && activeEl !== scan;
      if (shipVisible && !busy && activeEl !== scan) scan.focus();
    }, 800);

    $$(".tab").forEach(function (t) {
      t.addEventListener("click", function () {
        $$(".tab").forEach(function (x) { x.classList.remove("active"); });
        $$(".view").forEach(function (v) { v.classList.remove("active"); });
        t.classList.add("active");
        $("#view-" + t.dataset.tab).classList.add("active");
        if (t.dataset.tab === "ship") $("#scan-input").focus();
      });
    });

    $("#btn-copy").addEventListener("click", function () { if (active) copyText(active.id); });
    $("#btn-done").addEventListener("click", completeOrder);
    $("#btn-undo").addEventListener("click", undoScan);
    $("#btn-discard").addEventListener("click", function () {
      if (confirm("Discard this order without logging it?")) discardOrder();
    });
    $("#btn-pass2").addEventListener("click", startPass2);
    $$(".type-btn").forEach(function (b) {
      b.addEventListener("click", function () { setType(b.dataset.type); });
    });

    $("#btn-zip-check").addEventListener("click", checkZip);
    $("#zip-input").addEventListener("keydown", function (e) { if (e.key === "Enter") checkZip(); });
    $("#btn-mark-2day").addEventListener("click", mark2day);

    $("#btn-export").addEventListener("click", exportCsv);
    $("#btn-clear-log").addEventListener("click", function () {
      if (confirm("Clear the entire shipment log? Export a CSV first if you need it.")) {
        log = [];
        Store.saveLog(log);
        render();
      }
    });
  }

  /* ------------------------------------------------------------------ *
   * Boot
   * ------------------------------------------------------------------ */

  bindUi();
  bindSettings();
  renderCommandSheet();
  renderZipList();
  render();
  $("#scan-input").focus();

  // Ship date rolls over at midnight without a reload.
  setInterval(renderPills, 60000);
})();
