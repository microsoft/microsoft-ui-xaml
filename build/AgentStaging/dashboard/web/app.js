"use strict";

const REFRESH_MS = 30000;
const EXTRA = { interval: "hours (1-4)", "approve-revert": "incident id", "invalidate-lkg": "LKG tag", eject: "PR number" };
const EXTRA_KEY = { interval: "hours", "approve-revert": "incident", "invalidate-lkg": "tag", eject: "pr" };

function el(tag, text) {
  const node = document.createElement(tag);
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
}

function facts(target, pairs) {
  const dl = document.getElementById(target);
  dl.replaceChildren();
  for (const [k, v] of pairs) {
    dl.append(el("dt", k), el("dd", v === undefined || v === null || v === "" ? "-" : v));
  }
}

function table(target, columns, rows) {
  const t = document.getElementById(target);
  t.replaceChildren();
  const head = el("tr");
  columns.forEach(([label]) => head.append(el("th", label)));
  t.append(head);
  if (!rows || rows.length === 0) {
    const tr = el("tr");
    const td = el("td", "none");
    td.colSpan = columns.length;
    tr.append(td);
    t.append(tr);
    return;
  }
  for (const row of rows) {
    const tr = el("tr");
    columns.forEach(([, fn]) => tr.append(el("td", fn(row))));
    t.append(tr);
  }
}

function render(s) {
  const health = document.getElementById("health");
  health.textContent = s.health;
  health.className = "badge " + s.health;
  document.getElementById("updated").textContent = "updated " + s.generatedAt;
  const p = s.pipeline;
  facts("pipeline-facts", [
    ["Consecutive failures", p.consecutiveFailures], ["Intake frozen", p.frozen], ["Stalled", p.stalled],
    ["Kill switch", p.killSwitch ? "ON (" + p.killSwitchReason + ")" : "off"],
    ["Last validated", p.lastValidatedSha], ["Last result", p.lastResult],
    ["Interval (h)", p.validationIntervalHours], ["Promotion paused", p.promotionPaused],
  ]);
  const l = s.lkg || {};
  facts("lkg-facts", [["Tag", l.tag], ["Commit", l.sha], ["Created", l.createdAt], ["PRs", (l.prs || []).length],
    ["Promotable", l.promotable === false ? "no: " + l.notPromotableReason : "yes"]]);
  table("incident-table", [["Id", (i) => i.id], ["Kind", (i) => i.kind], ["State", (i) => i.state],
    ["Culprits", (i) => (i.culprits || []).map((n) => "#" + n).join(" ")],
    ["Suspects", (i) => (i.suspects || []).map((n) => "#" + n).join(" ")], ["ADO", (i) => i.adoTaskId]], s.openIncidents);
  table("run-table", [["Run", (r) => r.runId], ["Commit", (r) => (r.sha || "").slice(0, 10)], ["Result", (r) => r.result],
    ["Failure", (r) => r.failureType], ["PRs", (r) => (r.window || []).length], ["Finished", (r) => r.finishedAt]], s.runs);
  table("promotion-table", [["Branch", (r) => r.branch], ["PR", (r) => r.pr ? "#" + r.pr : ""], ["State", (r) => r.state],
    ["Attempts", (r) => r.attempts], ["Opened", (r) => r.openedAt]], s.promotions);
  table("audit-table", [["At", (a) => a.at], ["Actor", (a) => a.actor], ["Action", (a) => a.action],
    ["Target", (a) => a.target], ["Result", (a) => a.result], ["Reason", (a) => a.reason]], s.audit);
}

async function refresh() {
  try {
    const response = await fetch("/api/status", { credentials: "same-origin" });
    if (response.ok) render(await response.json());
  } catch (error) {
    document.getElementById("updated").textContent = "refresh failed: " + error;
  }
}

document.getElementById("control").addEventListener("change", (e) => {
  const label = document.getElementById("extra-label");
  label.hidden = !EXTRA[e.target.value];
  label.firstChild.textContent = (EXTRA[e.target.value] || "Value") + " ";
});

document.getElementById("control-form").addEventListener("submit", async (e) => {
  e.preventDefault();
  const control = document.getElementById("control").value;
  const reason = document.getElementById("reason").value.trim();
  const body = { control, reason, confirm: false };
  if (EXTRA_KEY[control]) body[EXTRA_KEY[control]] = document.getElementById("extra").value.trim();
  if (!window.confirm(`Apply "${control}"?\nReason: ${reason}`)) return;
  body.confirm = true;
  const response = await fetch("/api/command", {
    method: "POST", credentials: "same-origin", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body),
  });
  const payload = await response.json().catch(() => ({}));
  document.getElementById("control-result").textContent = response.ok ? "Applied and audited." : "Rejected: " + (payload.error || response.status);
  refresh();
});

refresh();
setInterval(refresh, REFRESH_MS);
