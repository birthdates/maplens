(() => {
  let currentReport = null;
  let activeGroup = "by_library";

  const $ = (id) => document.getElementById(id);

  function fmtBytes(n) {
    if (n < 1024) return `${n} B`;
    if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KiB`;
    return `${(n / (1024 * 1024)).toFixed(2)} MiB`;
  }

  function fmtDelta(d) {
    if (d === 0) return "0 B";
    return `${d > 0 ? "+" : "-"}${fmtBytes(Math.abs(d))}`;
  }

  function escapeHtml(s) {
    return String(s).replace(/[&<>"']/g, (c) => (
      { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]
    ));
  }

  async function loadSamples() {
    const res = await fetch("/api/samples");
    const samples = await res.json();
    const sel = $("sample-select");
    const base = $("diff-base");
    const cand = $("diff-cand");
    [sel, base, cand].forEach((el) => (el.innerHTML = ""));

    samples.forEach((s) => {
      [sel, base, cand].forEach((el) => {
        const opt = document.createElement("option");
        opt.value = s.name;
        opt.textContent = s.name;
        el.appendChild(opt);
      });
    });

    if (samples.length >= 2) {
      base.value = samples[0].name;
      cand.value = samples[1].name;
    }
    if (samples.length > 0) {
      await fetchSample(samples[0].name);
    }
  }

  async function fetchSample(name) {
    const res = await fetch(`/api/sample?name=${encodeURIComponent(name)}`);
    const report = await res.json();
    renderReport(report);
  }

  function renderReport(r) {
    currentReport = r;
    $("kpi-total").textContent = fmtBytes(r.total_size);
    $("kpi-format").textContent = `${r.format} · ${r.title}`;
    $("kpi-flash").textContent = fmtBytes(r.flash_size);
    $("kpi-ram").textContent = fmtBytes(r.ram_size);
    $("kpi-symbols").textContent = `${r.total_symbols} syms`;
    $("kpi-templates").textContent = `${r.template_symbols} template instantiations`;

    // Memory regions
    const regPanel = $("regions-panel");
    const regList = $("regions-list");
    if (r.regions && r.regions.length > 0) {
      regPanel.classList.remove("hidden");
      regList.innerHTML = r.regions.map((reg) => {
        const pct = reg.length > 0 ? Math.min(100, (reg.used / reg.length) * 100) : 0;
        const warn = pct > 75 ? "warn" : "";
        return `<div class="region-item">
          <div class="region-top">
            <span class="region-name">${escapeHtml(reg.name)}</span>
            <span class="mono">${fmtBytes(reg.used)} / ${fmtBytes(reg.length)} (${pct.toFixed(1)}%)</span>
          </div>
          <div class="progress-track"><div class="progress-fill ${warn}" style="width:${pct.toFixed(1)}%"></div></div>
        </div>`;
      }).join("");
    } else {
      regPanel.classList.add("hidden");
    }

    renderGroupBars();
    renderSections(r);
    renderTemplates(r);
    renderSymbolsTable();
  }

  function renderGroupBars() {
    if (!currentReport) return;
    const list = currentReport[activeGroup] || [];
    const max = list.length ? list[0].total_size : 1;
    $("breakdown-bars").innerHTML = list.slice(0, 10).map((g) => {
      const w = (g.total_size / max) * 100;
      return `<div class="bar-row">
        <span class="bar-label" title="${escapeHtml(g.key)}">${escapeHtml(g.key)}</span>
        <div class="bar-track"><div class="bar-fill" style="width:${w.toFixed(1)}%"></div></div>
        <span class="bar-val">${fmtBytes(g.total_size)}</span>
      </div>`;
    }).join("");
  }

  function renderSections(r) {
    const max = r.sections.length ? r.sections[0].size : 1;
    $("section-bars").innerHTML = r.sections.map((s) => {
      const w = (s.size / max) * 100;
      return `<div class="bar-row">
        <span class="bar-label">${escapeHtml(s.name)}</span>
        <div class="bar-track"><div class="bar-fill ${escapeHtml(s.category)}" style="width:${w.toFixed(1)}%"></div></div>
        <span class="bar-val">${fmtBytes(s.size)}</span>
      </div>`;
    }).join("");
  }

  function renderTemplates(r) {
    const list = r.template_bloat || [];
    if (!list.length) {
      $("template-list").innerHTML = `<div class="tpl-meta">No C++ template clusters detected in this map.</div>`;
      return;
    }
    $("template-list").innerHTML = list.slice(0, 5).map((tc) => `
      <div class="tpl-row">
        <span class="tpl-name">${escapeHtml(tc.base_name)}</span>
        <span class="tpl-meta">${tc.instance_count}x · ${fmtBytes(tc.total_size)}</span>
      </div>
    `).join("");
  }

  function renderSymbolsTable() {
    if (!currentReport) return;
    const q = $("symbol-search").value.trim().toLowerCase();
    const cat = $("category-filter").value;
    const filtered = (currentReport.symbols || []).filter((s) => {
      if (cat !== "all" && s.category !== cat) return false;
      if (!q) return true;
      return s.demangled.toLowerCase().includes(q) ||
             s.library.toLowerCase().includes(q) ||
             s.section.toLowerCase().includes(q);
    });
    const max = filtered.length ? filtered[0].size : 1;
    $("symbols-tbody").innerHTML = filtered.slice(0, 80).map((s) => {
      const w = (s.size / max) * 100;
      return `<tr>
        <td class="sym-name" title="${escapeHtml(s.demangled)}">${escapeHtml(s.demangled)}</td>
        <td><span class="sec-tag">${escapeHtml(s.section)}</span></td>
        <td class="mono">${escapeHtml(s.library)}</td>
        <td class="num">${fmtBytes(s.size)}</td>
        <td><div class="bar-track"><div class="bar-fill ${escapeHtml(s.category)}" style="width:${w.toFixed(1)}%"></div></div></td>
      </tr>`;
    }).join("");
  }

  async function runDiff() {
    const base = $("diff-base").value;
    const cand = $("diff-cand").value;
    const res = await fetch(`/api/diff?baseline=${encodeURIComponent(base)}&candidate=${encodeURIComponent(cand)}`);
    const d = await res.json();

    $("diff-total").textContent = fmtDelta(d.delta_total);
    $("diff-total").className = `kpi-value ${d.delta_total > 0 ? "diff-delta pos" : "diff-delta neg"}`;
    $("diff-pct").textContent = `${d.delta_percent >= 0 ? "+" : ""}${d.delta_percent.toFixed(2)}% vs baseline`;
    $("diff-flash").textContent = fmtDelta(d.delta_flash);
    $("diff-ram").textContent = fmtDelta(d.delta_ram);
    $("diff-counts").textContent = `+${d.added_count} / -${d.removed_count} / ~${d.changed_count}`;

    $("diff-regressions").innerHTML = (d.top_regressions || []).slice(0, 10).map((e) => `
      <div class="diff-row">
        <span class="diff-sym" title="${escapeHtml(e.demangled)}">${escapeHtml(e.demangled)}</span>
        <span class="diff-delta pos">${fmtDelta(e.delta)}</span>
      </div>
    `).join("") || `<div class="kpi-meta">No regressions detected.</div>`;

    $("diff-savings").innerHTML = (d.top_savings || []).slice(0, 10).map((e) => `
      <div class="diff-row">
        <span class="diff-sym" title="${escapeHtml(e.demangled)}">${escapeHtml(e.demangled)}</span>
        <span class="diff-delta neg">${fmtDelta(e.delta)}</span>
      </div>
    `).join("") || `<div class="kpi-meta">No size reductions detected.</div>`;
  }

  // Event bindings
  document.querySelectorAll(".seg-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".seg-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      const view = btn.dataset.view;
      $("view-inspect").classList.toggle("hidden", view !== "inspect");
      $("view-diff").classList.toggle("hidden", view !== "diff");
      if (view === "diff") runDiff();
    });
  });

  document.querySelectorAll(".pill").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".pill").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      activeGroup = btn.dataset.group;
      renderGroupBars();
    });
  });

  $("sample-select").addEventListener("change", (e) => fetchSample(e.target.value));
  $("symbol-search").addEventListener("input", renderSymbolsTable);
  $("category-filter").addEventListener("change", renderSymbolsTable);
  $("run-diff-btn").addEventListener("click", runDiff);

  $("file-input").addEventListener("change", async (e) => {
    const file = e.target.files[0];
    if (!file) return;
    const text = await file.text();
    const res = await fetch(`/api/analyze?name=${encodeURIComponent(file.name)}`, {
      method: "POST",
      headers: { "Content-Type": "text/plain" },
      body: text,
    });
    const report = await res.json();
    renderReport(report);
  });

  loadSamples();
})();
