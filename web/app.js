/* Dashboard logic. The simulation itself runs in C++ (web/wasm/cache.js);
   this file collects input, calls Module.runSimulation() and draws the reply. */
(function () {
  "use strict";

  var state = {
    module: null,
    ready: false,
    frames: [],
    index: -1,
    timer: null,
    hitChart: null,
    compareChart: null,
  };

  function $(id) {
    return document.getElementById(id);
  }

  function fmt(value) {
    if (value === null || value === undefined || Number.isNaN(Number(value))) return "–";
    return String(Math.round(Number(value) * 100) / 100);
  }

  function hex(value) {
    return "0x" + Number(value).toString(16).toUpperCase();
  }

  function showError(element, message) {
    element.textContent = message || "";
    element.style.display = message ? "block" : "none";
  }

  /* ---------- engine ---------- */

  function applyChartDefaults() {
    if (typeof Chart === "undefined") return;
    Chart.defaults.font.family =
      'Inter, -apple-system, "Segoe UI", system-ui, sans-serif';
    Chart.defaults.font.size = 11;
    Chart.defaults.color = "#9aa5b6";
  }

  function startEngine() {
    if (typeof createCacheModule !== "function") {
      setEngineState(false, "Engine file missing — run the wasm build");
      return;
    }
    createCacheModule({ locateFile: function (path) { return "wasm/" + path; } })
      .then(function (module) {
        state.module = module;
        state.ready = true;
        setEngineState(true, "C++ engine ready");
      })
      .catch(function (error) {
        setEngineState(false, "Engine failed to load");
        showError($("configError"), "The WebAssembly engine could not start: " + error);
      });
  }

  function setEngineState(ok, text) {
    $("engineDot").className = "dot " + (ok ? "dot-ok" : "dot-bad");
    $("engineText").textContent = text;
  }

  function callEngine(request) {
    return JSON.parse(state.module.runSimulation(JSON.stringify(request)));
  }

  /* ---------- configuration ---------- */

  function readConfig() {
    return {
      cacheSize: Math.round(Number($("cacheSizeInput").value)),
      blockSize: Math.round(Number($("blockSizeInput").value)),
      numSets: Math.round(Number($("numSetsInput").value)),
      policy: $("policySelect").value,
    };
  }

  function isPowerOfTwo(value) {
    return Number.isInteger(value) && value > 0 && (value & (value - 1)) === 0;
  }

  // Mirrors the checks in the C++ engine, so the shape line stays honest.
  function checkConfig(config) {
    if (!isPowerOfTwo(config.cacheSize)) return "Cache size must be a power of two.";
    if (!isPowerOfTwo(config.blockSize)) return "Block size must be a power of two.";
    if (!isPowerOfTwo(config.numSets)) return "Number of sets must be a power of two.";
    if (config.blockSize > config.cacheSize) return "Block size is larger than the cache.";
    var lines = config.cacheSize / config.blockSize;
    if (config.numSets > lines) return "More sets than blocks. Use fewer sets.";
    var ways = lines / config.numSets;
    if (ways > 64) return "A set can hold at most 64 blocks.";
    if (config.policy === "direct" && ways !== 1) {
      return "Direct mapping needs one way per set. Set number of sets to " + lines + ".";
    }
    return "";
  }

  function updateShape() {
    var config = readConfig();
    var error = checkConfig(config);
    showError($("configError"), error);

    if (error) {
      $("shapeHint").textContent = "";
      $("shapeFormula").textContent = "";
      return;
    }
    var ways = config.cacheSize / config.blockSize / config.numSets;
    $("shapeHint").textContent = ways + "-way " + (ways === 1 ? "direct mapped" : "set associative");
    $("shapeFormula").textContent =
      "lines = " + config.cacheSize + " / " + config.blockSize + " = " +
      (config.cacheSize / config.blockSize) + " · ways = " +
      (config.cacheSize / config.blockSize) + " / " + config.numSets + " = " + ways +
      " · tag + set + offset = " +
      Math.log2(config.numSets) + " + " + Math.log2(config.blockSize) + " bits";
  }

  /* ---------- addresses ---------- */

  // Accepts "16, 0x20 32" and newlines. Returns { addresses } or { error }.
  function parseAddresses(text) {
    var tokens = text.split(/[\s,;]+/).filter(function (token) { return token.length > 0; });
    if (tokens.length === 0) return { error: "Add at least one memory address." };
    var addresses = [];
    for (var i = 0; i < tokens.length; i += 1) {
      var token = tokens[i];
      var value = /^0[xX][0-9a-fA-F]+$/.test(token) ? parseInt(token, 16) : Number(token);
      if (!Number.isFinite(value) || value < 0 || Math.floor(value) !== value) {
        return { error: "Address '" + token + "' is not a whole number." };
      }
      if (value > 0xffffffff) {
        return { error: "Address '" + token + "' is too large. Use 0xFFFFFFFF at most." };
      }
      addresses.push(value);
    }
    if (addresses.length > 4096) return { error: "Too many addresses. The limit is 4096." };
    return { addresses: addresses };
  }

  /* ---------- simulation ---------- */

  function simulate() {
    var config = readConfig();
    var configError = checkConfig(config);
    if (configError) {
      showError($("configError"), configError);
      return;
    }
    var parsed = parseAddresses($("addressesInput").value);
    if (parsed.error) {
      showError($("addressError"), parsed.error);
      return;
    }
    if (!state.ready) {
      showError($("addressError"), "The engine is not ready yet. Wait a moment.");
      return;
    }
    showError($("addressError"), "");
    showError($("compareError"), "");

    var request = {
      mode: "single",
      policy: config.policy,
      cacheSize: config.cacheSize,
      blockSize: config.blockSize,
      numSets: config.numSets,
      addresses: parsed.addresses,
    };

    var reply;
    try {
      reply = callEngine(request);
    } catch (problem) {
      showError($("addressError"), "The engine returned an unexpected reply: " + problem);
      return;
    }
    if (!reply.ok) {
      showError($("addressError"), reply.error);
      return;
    }

    stopPlay();
    state.frames = reply.frames;
    state.config = reply.config;
    state.index = 0;
    renderStep(0);
  }

  /* ---------- stepping ---------- */

  function goTo(index) {
    if (state.frames.length === 0) return;
    var clamped = Math.max(0, Math.min(index, state.frames.length - 1));
    if (state.index === clamped && $("accessBadge").textContent !== "Idle") return;
    state.index = clamped;
    renderStep(clamped);
  }

  function next() {
    if (state.frames.length === 0) return;
    if (state.index >= state.frames.length - 1) {
      stopPlay();
      return;
    }
    goTo(state.index + 1);
  }

  function play() {
    if (state.frames.length === 0 || state.timer) {
      stopPlay();
      return;
    }
    if (state.index >= state.frames.length - 1) goTo(0);
    else if (state.index < 0) goTo(0);
    setPlaying(true);
    state.timer = window.setInterval(function () {
      if (state.index >= state.frames.length - 1) {
        stopPlay();
        return;
      }
      next();
    }, 700);
  }

  function stopPlay() {
    if (state.timer) window.clearInterval(state.timer);
    state.timer = null;
    setPlaying(false);
  }

  function setPlaying(playing) {
    $("playButton").setAttribute("data-state", playing ? "playing" : "idle");
    $("playLabel").textContent = playing ? "Pause" : "Play";
  }

  function reset() {
    stopPlay();
    if (state.frames.length > 0) {
      state.index = 0;
      renderStep(0);
    } else {
      state.index = -1;
      renderEmpty();
    }
  }

  /* ---------- drawing ---------- */

  function renderStep(index) {
    var frame = state.frames[index];
    if (!frame) {
      renderEmpty();
      return;
    }
    $("stepLabel").textContent =
      "Access " + (index + 1) + " of " + state.frames.length;

    $("accessAddress").textContent = hex(frame.address) + " (" + frame.address + ")";
    var badge = $("accessBadge");
    badge.textContent = frame.hit ? "HIT" : "MISS";
    badge.className = "badge " + (frame.hit ? "badge-hit" : "badge-miss");

    renderBreakdown(frame);
    renderNote(frame);
    renderCache(frame);
    renderStats(frame.stats);
    updatePreviousNext();
  }

  function renderBreakdown(frame) {
    var config = state.config;
    var offsetBits = Math.log2(config.blockSize);
    var setBits = Math.log2(config.numSets);
    var totalBits = Math.max(16, Math.ceil(Math.log2(Math.max(frame.address + 1, 2))));
    var tagBits = totalBits - offsetBits - setBits;
    var binary = frame.address.toString(2).padStart(totalBits, "0");
    var tag = binary.slice(0, tagBits);
    var set = binary.slice(tagBits, tagBits + setBits);
    var offset = binary.slice(tagBits + setBits);

    $("breakdown").innerHTML =
      '<div class="bits">' +
      '<span class="bit-group bit-tag" style="flex:' + tagBits + '">' +
      (tag || "0") + "</span>" +
      '<span class="bit-group bit-set" style="flex:' + setBits + '">' +
      (set || "0") + "</span>" +
      '<span class="bit-group bit-offset" style="flex:' + offsetBits + '">' +
      (offset || "0") + "</span>" +
      "</div>" +
      '<div class="bits-legend">' +
      "<span>tag = " + frame.tag + "</span>" +
      "<span>set = " + frame.setIndex + "</span>" +
      "<span>offset = " + frame.offset + "</span>" +
      "</div>" +
      '<div class="chips-line">' +
      '<span class="pill">block ' + frame.blockNumber + "</span>" +
      '<span class="pill">line ' + (frame.lineIndex + 1) + "</span>" +
      "<span class=\"pill\">address " + frame.address + "</span>" +
      "</div>";
  }

  function renderNote(frame) {
    var note;
    if (frame.hit) {
      note = "Hit: tag " + frame.tag + " is already in set " + frame.setIndex +
        ", so no memory block is loaded.";
    } else if (frame.compulsory) {
      note = "Miss: block " + frame.blockNumber + " is touched for the first time (compulsory miss).";
    } else if (frame.evicted) {
      note = "Miss: set " + frame.setIndex + " is full, so block " + frame.evictedBlock +
        " (tag " + frame.evictedTag + ") is replaced by block " + frame.blockNumber + ".";
    } else {
      note = "Miss: a free line in set " + frame.setIndex + " takes block " + frame.blockNumber + ".";
    }
    $("accessNote").textContent = note;
  }

  function renderCache(frame) {
    var host = $("cacheGrid");
    host.innerHTML = "";
    var ways = frame.sets[0] ? frame.sets[0].length : 0;
    $("cacheHint").textContent =
      frame.sets.length + " sets · " + ways + (ways === 1 ? " way" : " ways");

    frame.sets.forEach(function (lines, setIndex) {
      var row = document.createElement("div");
      row.className = "set-row" + (setIndex === frame.setIndex ? " set-row-active" : "");

      var label = document.createElement("span");
      label.className = "set-label";
      label.textContent = "Set " + setIndex;
      row.appendChild(label);

      lines.forEach(function (line, way) {
        var cell = document.createElement("div");
        var justFilled = setIndex === frame.setIndex && way === frame.lineIndex && !frame.hit;
        var justHit = setIndex === frame.setIndex && way === frame.lineIndex && frame.hit;
        cell.className = "line" +
          (line.valid ? " line-valid" : " line-empty") +
          (justFilled ? " line-filled" : "") +
          (justHit ? " line-hit" : "");

        if (line.valid) {
          cell.innerHTML =
            '<span class="line-tag">tag ' + line.tag + "</span>" +
            '<span class="line-meta">blk ' + line.blockNumber + "</span>";
          cell.title = "Valid line, tag " + line.tag + ", block " + line.blockNumber;
        } else {
          cell.innerHTML = '<span class="line-tag">empty</span>';
          cell.title = "No line loaded in this way";
        }
        if (lines.length > 1) {
          cell.title += " (way " + (way + 1) + ")";
        }
        row.appendChild(cell);
      });
      host.appendChild(row);
    });
  }

  function renderStats(stats) {
    $("statsHits").textContent = stats.hits;
    $("statsMisses").textContent = stats.misses;
    $("statsHitRate").textContent = fmt(stats.hitRate) + "%";
    $("statsCompulsory").textContent = stats.compulsoryMisses;
    drawHitChart(stats);
  }

  function renderEmpty() {
    $("stepLabel").textContent = "No simulation yet";
    $("accessAddress").textContent = "—";
    $("accessBadge").textContent = "Idle";
    $("accessBadge").className = "badge";
    $("breakdown").innerHTML = "";
    $("accessNote").textContent = "";
    $("cacheGrid").innerHTML = '<p class="empty-state">Run a simulation to fill the cache.</p>';
    $("statsHits").textContent = "0";
    $("statsMisses").textContent = "0";
    $("statsHitRate").textContent = "0%";
    $("statsCompulsory").textContent = "0";
  }

  function updatePreviousNext() {
    var atStart = state.index <= 0;
    var atEnd = state.index >= state.frames.length - 1;
    $("prevButton").disabled = atStart;
    $("nextButton").disabled = atEnd;
  }

  /* ---------- charts ---------- */

  function drawHitChart(stats) {
    var canvas = $("hitChart");
    if (typeof Chart === "undefined" || !canvas) return;
    var data = {
      labels: ["Hits", "Misses"],
      datasets: [{
        data: [stats.hits, stats.misses],
        backgroundColor: ["#22d3ee", "#fb7185"],
        borderColor: "#150e2a",
        borderWidth: 2,
      }],
    };
    if (state.hitChart) {
      state.hitChart.data = data;
      state.hitChart.update();
      return;
    }
    state.hitChart = new Chart(canvas, {
      type: "doughnut",
      data: data,
      options: {
        responsive: true,
        maintainAspectRatio: false,
        cutout: "58%",
        plugins: {
          legend: { position: "bottom", labels: { color: "#b8abdd", boxWidth: 12, padding: 14 } },
        },
      },
    });
  }

  function drawCompareChart(results) {
    var canvas = $("compareChart");
    if (typeof Chart === "undefined" || !canvas) return;
    var labels = results.map(function (row) { return row.name; });
    var values = results.map(function (row) { return row.stats.hitRate; });
    var data = {
      labels: labels,
      datasets: [{
        label: "Hit rate (%)",
        data: values,
        backgroundColor: "#a855f7",
        borderRadius: 5,
        barThickness: 16,
      }],
    };
    var options = {
      indexAxis: "y",
      responsive: true,
      maintainAspectRatio: false,
      scales: {
        x: {
          beginAtZero: true,
          max: 100,
          ticks: { color: "#b8abdd" },
          grid: { color: "rgba(168, 85, 247, 0.16)" },
        },
        y: { ticks: { color: "#ded2f5" }, grid: { display: false } },
      },
      plugins: {
        legend: { display: false },
        tooltip: {
          callbacks: {
            label: function (item) { return item.parsed.x + "% hit rate"; },
          },
        },
      },
    };
    if (state.compareChart) {
      state.compareChart.data = data;
      state.compareChart.update();
      return;
    }
    state.compareChart = new Chart(canvas, {
      type: "bar",
      data: data,
      options: options,
    });
  }

  /* ---------- comparison ---------- */

  // Builds cache shapes that are valid and interesting next to the current one.
  function buildVariants(config) {
    var variants = [];
    var lines = config.cacheSize / config.blockSize;
    var ways = lines / config.numSets;

    variants.push({
      name: "Current · " + config.policy.toUpperCase(),
      cacheSize: config.cacheSize,
      blockSize: config.blockSize,
      numSets: config.numSets,
      policy: config.policy,
    });

    if (ways > 1) {
      variants.push({
        name: "Fully associative · LRU",
        cacheSize: config.cacheSize,
        blockSize: config.blockSize,
        numSets: 1,
        policy: "lru",
      });
      if (config.policy !== "fifo") {
        variants.push({
          name: "FIFO instead of LRU",
          cacheSize: config.cacheSize,
          blockSize: config.blockSize,
          numSets: config.numSets,
          policy: "fifo",
        });
      }
      if (config.policy !== "lru") {
        variants.push({
          name: "LRU instead of FIFO",
          cacheSize: config.cacheSize,
          blockSize: config.blockSize,
          numSets: config.numSets,
          policy: "lru",
        });
      }
    }

    variants.push({
      name: "Direct mapped",
      cacheSize: config.cacheSize,
      blockSize: config.blockSize,
      numSets: lines,
      policy: "direct",
    });

    if (config.cacheSize * 2 <= (1 << 20)) {
      variants.push({
        name: "Double cache size",
        cacheSize: config.cacheSize * 2,
        blockSize: config.blockSize,
        numSets: config.numSets * 2,
        policy: config.policy === "direct" ? "direct" : config.policy,
      });
    }
    if (config.numSets >= 2 && config.blockSize * 2 <= config.cacheSize) {
      variants.push({
        name: "Double block size",
        cacheSize: config.cacheSize,
        blockSize: config.blockSize * 2,
        numSets: config.numSets / 2,
        policy: config.policy === "direct" ? "direct" : config.policy,
      });
    }

    // Drop duplicates and shapes the engine would reject.
    var seen = {};
    return variants.filter(function (variant) {
      var key = [variant.cacheSize, variant.blockSize, variant.numSets, variant.policy].join("/");
      if (seen[key]) return false;
      seen[key] = true;
      return checkConfig(variant) === "";
    });
  }

  function runCompare() {
    var config = readConfig();
    if (checkConfig(config)) {
      showError($("compareError"), checkConfig(config));
      return;
    }
    var parsed = parseAddresses($("addressesInput").value);
    if (parsed.error) {
      showError($("compareError"), parsed.error);
      return;
    }
    if (!state.ready) {
      showError($("compareError"), "The engine is not ready yet.");
      return;
    }
    showError($("compareError"), "");

    var variants = buildVariants(config);
    var reply = callEngine({
      mode: "compare",
      addresses: parsed.addresses,
      configs: variants,
    });
    if (!reply.ok) {
      showError($("compareError"), reply.error);
      return;
    }
    renderCompare(reply.results);
  }

  function renderCompare(results) {
    var body = $("compareBody");
    body.innerHTML = "";
    results.forEach(function (row) {
      var tr = document.createElement("tr");
      var cells = [
        row.name,
        row.config.cacheSize + " B",
        row.config.blockSize + " B",
        row.config.numSets,
        row.config.ways,
        row.config.policy,
        row.stats.hits,
        row.stats.misses,
        fmt(row.stats.hitRate) + "%",
      ];
      cells.forEach(function (text) {
        var td = document.createElement("td");
        td.textContent = text;
        tr.appendChild(td);
      });
      body.appendChild(tr);
    });
    $("compareEmpty").style.display = results.length ? "none" : "block";
    drawCompareChart(results);
  }

  /* ---------- samples ---------- */

  function renderSamples() {
    var select = $("sampleSelect");
    select.innerHTML = "";

    var placeholder = document.createElement("option");
    placeholder.value = "";
    placeholder.textContent = "Choose a sample sequence";
    select.appendChild(placeholder);

    (window.SAMPLE_SEQUENCES || []).forEach(function (sample) {
      var option = document.createElement("option");
      option.value = sample.id;
      option.textContent = sample.name;
      option.title = sample.description;
      select.appendChild(option);
    });

    select.addEventListener("change", function () {
      var sample = (window.SAMPLE_SEQUENCES || []).find(function (item) {
        return item.id === select.value;
      });
      if (!sample) return;
      $("addressesInput").value = sample.addresses.join(", ");
      showError($("addressError"), "");
      simulate();
    });
  }

  /* ---------- wiring ---------- */

  function bind() {
    ["cacheSizeInput", "blockSizeInput", "numSetsInput", "policySelect"].forEach(function (id) {
      $(id).addEventListener("change", updateShape);
      $(id).addEventListener("input", updateShape);
    });
    $("simulateButton").addEventListener("click", simulate);
    $("compareButton").addEventListener("click", runCompare);
    $("nextButton").addEventListener("click", function () { stopPlay(); next(); });
    $("prevButton").addEventListener("click", function () { stopPlay(); goTo(state.index - 1); });
    $("playButton").addEventListener("click", play);
    $("resetButton").addEventListener("click", reset);
    $("clearButton").addEventListener("click", function () {
      $("addressesInput").value = "";
      showError($("addressError"), "");
    });
    $("addressesInput").addEventListener("keydown", function (event) {
      if ((event.ctrlKey || event.metaKey) && event.key === "Enter") simulate();
    });
  }

  applyChartDefaults();
  renderSamples();
  bind();
  updateShape();
  var firstSample = (window.SAMPLE_SEQUENCES || [])[0];
  if (firstSample) {
    $("addressesInput").value = firstSample.addresses.join(", ");
    $("sampleSelect").value = firstSample.id;
  }
  startEngine();
})();
