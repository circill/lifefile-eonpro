# Rx Ship Station

A scanner-driven companion app for the **LifeFile + EONPro (WellMedr)** prescription shipping
workflow. It runs in a browser tab next to LifeFile and EONPro and is driven almost entirely by
your barcode scanner — the goal is more orders shipped per day with fewer clicks, less retyping,
and fewer "oops, wrong service type" retries.

No installation, no server, no API access required: it's a static web page.

## Quick start

```bash
# from this folder — any static server works
python3 -m http.server 8080
# then open http://localhost:8080 in the browser next to LifeFile/EONPro
```

> Serving over `localhost` (rather than double-clicking `index.html`) is recommended so the
> clipboard auto-copy works everywhere.

Click into the page once, then just scan. The scan box refocuses itself.

## What it does for each step of your day

| Your current step | What the app does |
|---|---|
| Scan first Rx label, order populates | First scan starts an order here too — and **auto-copies the order # to your clipboard**, so the EONPro photo-capture paste is just Ctrl+V. No more select-copy from LifeFile. |
| Scan remaining Rx labels | Counts items, catches **duplicates** (double-beep) and — the big one — **wrong-order labels in the container** (harsh buzz + red warning). Set the expected count and it chimes when the container is complete. |
| Red text: FEDEX PRIORITY / PROVIDER PICK UP / Rx Pros / ondansetron | Hit the matching type button (or scan its **command barcode**) and the correct step-by-step checklist appears, so no step is ever skipped. |
| Package type: always fedex-pak | Pinned on screen as a constant — one less thing to remember. |
| Ship date: always tomorrow | Computed and displayed in the header, the advisor panel, and inside the checklist (optionally skipping weekends). No date math at 4pm. |
| Overnight fails → switch to FedEx 2-Day | The **Service Advisor** remembers every ZIP area (by 3-digit prefix) where FedEx rejected overnight. Enter the destination ZIP *before* creating the label and it tells you up front to use 2-Day — killing the create-label → error → change-service → retry loop after the first occurrence. |
| Provider pickup: will-call scan, then provider-pickup scan | Two-pass verification: pass 1 builds the item list, pass 2 re-scans and **verifies every label**, instantly flagging anything missed or foreign. |
| OpenLoop / SIPAMed: switch EONPro clinic to SIPAMed, select tracking # | Baked into their checklists so the clinic switch (and switch-back) is never forgotten. |
| "Cataloged as shipped" | Every completed order is logged with timestamp, type, item count, service, and handle time. **Export CSV** any time. The header shows live orders/day and orders/hour. |

## The four order types

| Type | How you identify it | Flow |
|---|---|---|
| **FedEx Priority** | Red text `FEDEX PRIORITY` | Scan items → photo (order # pasted) → label: fedex-pak, tomorrow, overnight/2-Day → print → upload photo to match tracking # |
| **OpenLoop** | Name on order: **Rx Pros** | Same as FedEx Priority, then in EONPro: **switch clinic to SIPAMed**, match/store with the label's **tracking # selected** |
| **SIPAMed** | **Ondansetron** in the prescription | Identical flow to OpenLoop |
| **Provider Pickup** | Red text `PROVIDER PICK UP` | Will-call scan pass → provider-pickup verification pass → photo capture with order # → patient search (DOB + email) in a 2nd EONPro tab → print FedEx label (2-Day fallback) → photo of label |

## Command barcodes

The **Command Sheet** tab renders printable Code 128 barcodes (`CMD:FEDEX`, `CMD:PP`,
`CMD:DONE`, `CMD:UNDO`, `CMD:2DAY`, …). Print the sheet, tape it to the bench, and the whole
app is drivable without touching the keyboard or mouse.

## Settings that matter

- **Order # extraction pattern** — a regex applied to each scanned barcode; capture group 1 is
  the order number that groups items and gets copied for EONPro. Default `^(\d+)` handles
  `1234567-2`-style labels. There's a live tester in Settings — paste a real barcode from your
  labels and confirm the extracted order # looks right. **Do this first on day one.**
- **Ship date skips weekends** — on by default (Friday → Monday).
- **Learned 2-Day ZIP areas** — reviewable and removable in Settings.

All data lives in the browser's `localStorage` on the workstation. Nothing leaves the machine.
No patient PHI is ever entered or stored — only barcode strings, order numbers, ZIPs, and timestamps.

## Assumptions to verify (flag anything wrong)

1. **Barcode format** — assumed the Rx label barcode starts with the order number (e.g.
   `1234567-2`). If your labels differ, fix the regex in Settings and tell me the real format so
   I can change the default.
2. **SIPAMed orders** — confirmed identical to OpenLoop except identified by ondansetron.
3. **Overnight coverage** — learned per 3-digit ZIP prefix from actual FedEx rejections, since
   we have no FedEx API. One rejection teaches the whole area.
4. **Ship date** — always next business day; weekends skipped by default.

## Roadmap (needs access we don't have yet)

- **Browser extension**: auto-select `fedex-pak`, auto-fill tomorrow's date, and auto-paste the
  order # directly inside the LifeFile/EONPro pages — removing the last manual clicks.
- **LifeFile API integration**: pull order contents + shipping method automatically on first
  scan (no type button needed, expected item count pre-filled), push "shipped" status back.
- **FedEx rates/transit API**: authoritative overnight-vs-2-Day answer per destination instead
  of learned history.
