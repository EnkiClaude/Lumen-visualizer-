// Lumen sidebar. Talks to the plugin through JUCE's JavaScript bridge:
//   - Juce.getSliderState / getComboBoxState: two-way bound to plugin parameters
//   - Juce.getNativeFunction: calls into C++ (see LumenEditor::createWebOptions)
//   - backend events "meters", "learn" and "status": pushed from C++

import * as Juce from "./juce/index.js";

const backend = window.__JUCE__.backend;
const info = window.__JUCE__.initialisationData.lumen[0];
const paramInfo = Object.fromEntries(info.params.map((p) => [p.id, p]));

const native = Object.fromEntries(
  ["stepChoice", "randomise", "togglePopOut", "setOscPort", "learnStart",
   "learnCancel", "learnClear", "learnClearAll", "requestState", "chooseMedia", "clearMedia"]
    .map((name) => [name, Juce.getNativeFunction(name)]));

// Shorter labels than the host-facing parameter names, where those are long.
const labels = {
  fallbackBpm: "Free BPM",
  onsetSensitivity: "Onset Sensitivity",
  colourCycle: "Colour Cycle",
};
const cycleLabels = ["Off", "Scenes", "Palettes", "Both", "All"];
const nameOf = (id) => labels[id]
  ?? (/^fx\dAmt$/.test(id) ? "Amount" : /^fx\dDepth$/.test(id) ? "Reaction" : null)
  ?? paramInfo[id]?.name ?? id;

const icons = {
  learn: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6"><circle cx="10" cy="10" r="7.5"/><circle cx="6.5" cy="9" r=".9" fill="currentColor" stroke="none"/><circle cx="13.5" cy="9" r=".9" fill="currentColor" stroke="none"/><circle cx="8" cy="12.5" r=".9" fill="currentColor" stroke="none"/><circle cx="12" cy="12.5" r=".9" fill="currentColor" stroke="none"/><circle cx="10" cy="7" r=".9" fill="currentColor" stroke="none"/></svg>`,
  popout: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><rect x="2.5" y="4.5" width="12" height="11" rx="2"/><path d="M11 2.5h6.5V9M17.5 2.5 10 10"/></svg>`,
  shuffle: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M2.5 6h3c4 0 5 8 9 8h3M2.5 14h3c1.6 0 2.7-1.3 3.6-3M11 7c.9-.6 2-1 3.5-1h3M15.5 3.5 18 6l-2.5 2.5M15.5 11.5 18 14l-2.5 2.5"/></svg>`,
  left: `<svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M7.5 2 3.5 6l4 4"/></svg>`,
  photo: `<svg viewBox="0 0 30 30" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><rect x="3" y="5" width="24" height="20" rx="3"/><circle cx="10.5" cy="11.5" r="2.2"/><path d="M3.5 21.5 11 15l5 4.5 4-3.5 6.5 5.5"/></svg>`,
  video: `<svg viewBox="0 0 30 30" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><rect x="3" y="6" width="18" height="18" rx="3"/><path d="M21 12.5 27 9v12l-6-3.5z"/></svg>`,
  right: `<svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M4.5 2l4 4-4 4"/></svg>`,
};

const $ = (selector, root = document) => root.querySelector(selector);
const $$ = (selector, root = document) => [...root.querySelectorAll(selector)];

function el(tag, className, html) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (html !== undefined) node.innerHTML = html;
  return node;
}

// ---------------------------------------------------------------------------
// MIDI learn mode (UI state; the mapping itself lives in C++)

let learning = false;
let learnInfo = { target: "", mappings: {} };
const sliderRows = new Map();   // paramID -> row element(s)

function setLearning(on) {
  learning = on;
  document.body.classList.toggle("learning", on);
  $("#learn-button").classList.toggle("on", on);
  $("#learn-start").textContent = on ? "Stop MIDI Learn" : "Start MIDI Learn";
  if (!on) native.learnCancel();
}

function applyLearnState(state) {
  learnInfo = state;

  for (const [id, rows] of sliderRows) {
    for (const row of rows) {
      row.classList.toggle("armed", state.target === id);
      const badge = $(".badge", row);
      const mapping = state.mappings[id];
      badge.hidden = !mapping;
      badge.textContent = mapping ? mapping.replace(/^Ch\d+ /, "") : "";
      badge.title = mapping ?? "";
    }
  }

  const list = $("#mappings");
  list.replaceChildren();
  const ids = Object.keys(state.mappings);

  for (const id of ids) {
    const item = el("div", "mapping");
    item.append(el("span", "param", nameOf(id)), el("span", "badge", state.mappings[id]));
    const remove = el("button", "", "&times;");
    remove.title = "Remove mapping";
    remove.onclick = () => native.learnClear(id);
    item.append(remove);
    list.append(item);
  }

  const footer = el("div", "footer");
  footer.append(el("span", "", ids.length ? `${ids.length} mapped` : "No mappings yet"));
  if (ids.length) {
    const clear = el("button", "push small", "Clear All");
    clear.onclick = () => native.learnClearAll();
    footer.append(clear);
  }
  list.append(footer);
}

// ---------------------------------------------------------------------------
// Sliders

function formatValue(state, bipolar) {
  const { start, end, interval, label } = state.properties;
  const value = state.getScaledValue();
  const range = end - start;
  const digits = interval > 0 ? Math.min(2, Math.max(0, -Math.floor(Math.log10(interval))))
                              : range <= 2 ? 2 : 1;
  const sign = bipolar && value > 0.0049 ? "+" : "";
  return sign + value.toFixed(digits) + (label ? ` ${label}` : "");
}

function createSliderRow(id, { bipolar = false } = {}) {
  const state = Juce.getSliderState(id);
  const row = el("div", "slider-row");
  row.dataset.param = id;

  const name = el("span", "name");
  name.append(el("span", "", nameOf(id)));
  const badge = el("span", "badge");
  badge.hidden = true;
  name.append(badge);

  const slider = el("div", "slider" + (bipolar ? " bipolar" : ""));
  const track = el("div", "track");
  const fill = el("div", "fill");
  const thumb = el("div", "thumb");
  track.append(fill);
  slider.append(track, thumb);

  const value = el("span", "value");
  row.append(name, slider, value);

  const render = () => {
    const v = Math.min(1, Math.max(0, state.getNormalisedValue()));
    const from = bipolar ? Math.min(v, 0.5) : 0;
    const to = bipolar ? Math.max(v, 0.5) : v;
    fill.style.left = `${from * 100}%`;
    fill.style.width = `${(to - from) * 100}%`;
    thumb.style.left = `${v * 100}%`;
    value.textContent = formatValue(state, bipolar);
  };

  state.valueChangedEvent.addListener(render);
  state.propertiesChangedEvent.addListener(render);
  render();

  const setFromPointer = (event) => {
    const box = track.getBoundingClientRect();
    state.setNormalisedValue(Math.min(1, Math.max(0, (event.clientX - box.left) / box.width)));
    render();
  };

  slider.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    slider.setPointerCapture(event.pointerId);
    state.sliderDragStarted();
    setFromPointer(event);
  });
  slider.addEventListener("pointermove", (event) => {
    if (slider.hasPointerCapture(event.pointerId)) setFromPointer(event);
  });
  const endDrag = (event) => {
    if (!slider.hasPointerCapture(event.pointerId)) return;
    slider.releasePointerCapture(event.pointerId);
    state.sliderDragEnded();
  };
  slider.addEventListener("pointerup", endDrag);
  slider.addEventListener("pointercancel", endDrag);

  // Double-click resets to the default value.
  slider.addEventListener("dblclick", () => {
    state.sliderDragStarted();
    state.setNormalisedValue(paramInfo[id]?.default ?? 0);
    state.sliderDragEnded();
    render();
  });

  // In learn mode, the whole row arms (left click) or unmaps (right click).
  row.addEventListener("pointerdown", (event) => {
    if (learning && event.button === 0) native.learnStart(id);
  });
  row.addEventListener("contextmenu", () => {
    if (learning) native.learnClear(id);
  });

  if (!sliderRows.has(id)) sliderRows.set(id, []);
  sliderRows.get(id).push(row);
  return row;
}

// ---------------------------------------------------------------------------
// Choice parameters: pop-up menus, segmented controls, palette swatches

function bindChoice(id, onUpdate) {
  const state = Juce.getComboBoxState(id);
  const update = () => onUpdate(state.getChoiceIndex(), state.properties.choices);
  state.valueChangedEvent.addListener(update);
  state.propertiesChangedEvent.addListener(update);
  update();
  return state;
}

function bindSelect(select, id) {
  const state = bindChoice(id, (index, choices) => {
    if (select.options.length !== choices.length)
      select.replaceChildren(...choices.map((choice, i) => new Option(choice, i)));
    select.value = String(index);
  });
  select.addEventListener("change", () => state.setChoiceIndex(Number(select.value)));
}

function bindSegmented(container, id, displayNames) {
  const state = bindChoice(id, (index, choices) => {
    if (container.children.length !== choices.length) {
      container.replaceChildren(...choices.map((choice, i) => {
        const button = el("button", "", displayNames?.[i] ?? choice);
        button.title = choice;
        button.onclick = () => state.setChoiceIndex(i);
        return button;
      }));
    }
    [...container.children].forEach((button, i) => button.classList.toggle("selected", i === index));
  });
}

function buildPalettes() {
  const grid = $("#palettes");
  const state = Juce.getComboBoxState("palette");

  const chips = info.palettes.map((palette, i) => {
    const chip = el("button", "palette");
    const stops = [...palette.stops, palette.stops[0]];   // palettes loop
    const swatch = el("span", "swatch");
    swatch.style.background = `linear-gradient(90deg, ${stops.join(", ")})`;
    chip.append(swatch, el("span", "name", palette.name));
    chip.title = palette.name;
    chip.onclick = () => state.setChoiceIndex(i);
    grid.append(chip);
    return chip;
  });

  bindChoice("palette", (index) => chips.forEach((chip, i) => chip.classList.toggle("selected", i === index)));
}

// ---------------------------------------------------------------------------
// Modulation routes

function buildRoutes() {
  const container = $("#routes");

  for (let slot = 1; slot <= 8; ++slot) {
    const route = el("div", "route");
    const head = el("div", "route-head");
    const source = el("select");
    const destination = el("select");
    head.append(el("span", "route-number", String(slot)), source, el("span", "arrow", "&rarr;"), destination);
    route.append(head, createSliderRow(`mod${slot}Amt`, { bipolar: true }));
    container.append(route);

    bindSelect(source, `mod${slot}Src`);
    bindSelect(destination, `mod${slot}Dst`);

    const refresh = () => route.classList.toggle("active", source.value !== "0" && destination.value !== "0");
    Juce.getComboBoxState(`mod${slot}Src`).valueChangedEvent.addListener(refresh);
    Juce.getComboBoxState(`mod${slot}Dst`).valueChangedEvent.addListener(refresh);
    refresh();
  }
}

// ---------------------------------------------------------------------------
// Media and effect layers

// Effect menu groups, by effect name (the order inside the plugin is fixed for saved projects).
const effectGroups = [
  ["Motion", ["Zoom Pulse", "Ripple", "Swirl", "Kaleidoscope", "Mirror", "Tile", "Pixelate", "Glitch", "Shake"]],
  ["Lens", ["RGB Split", "Edge Glow", "Zoom Blur", "Bloom", "VHS"]],
  ["Colour", ["Hue Shift", "Palette Map", "Duotone", "Posterize", "Threshold", "Halftone", "Invert"]],
  ["Overlay", ["Scanlines", "Film Grain", "Vignette", "Strobe", "Light Leak", "Scope"]],
];

function bindEffectSelect(select, id) {
  const state = bindChoice(id, (index, choices) => {
    if (select.dataset.built !== String(choices.length)) {
      select.replaceChildren(new Option(choices[0] ?? "None", 0));
      for (const [label, names] of effectGroups) {
        const group = document.createElement("optgroup");
        group.label = label;
        for (const name of names) {
          const i = choices.indexOf(name);
          if (i > 0) group.append(new Option(name, i));
        }
        select.append(group);
      }
      select.dataset.built = String(choices.length);
    }
    select.value = String(index);
  });
  select.addEventListener("change", () => state.setChoiceIndex(Number(select.value)));
}

function buildLayers() {
  const container = $("#layers");

  for (let n = 1; n <= 6; ++n) {
    const layer = el("div", "layer");
    const head = el("div", "layer-head");
    const effect = el("select");
    head.append(el("span", "route-number", String(n)), effect);

    const body = el("div", "layer-body");
    const reactRow = el("div", "row");
    const source = el("select");
    reactRow.append(el("span", "row-label", "React to"), source);
    body.append(createSliderRow(`fx${n}Amt`), reactRow, createSliderRow(`fx${n}Depth`, { bipolar: true }));

    layer.append(head, body);
    container.append(layer);

    bindEffectSelect(effect, `fx${n}Type`);
    bindSelect(source, `fx${n}Src`);
    bindChoice(`fx${n}Type`, (index) => layer.classList.toggle("off", index === 0));
  }
}

function buildMedia() {
  bindSegmented($("#media-mode"), "mediaMode");
  bindSelect($("#media-rotate"), "mediaRotate");
  buildLayers();

  $("#media-icon").innerHTML = icons.photo;
  $("#media-choose").onclick = () => native.chooseMedia();
  $("#media-clear").onclick = () => native.clearMedia();

  // Files dropped on the web page can't be opened by path, so point people at the visuals.
  const zone = $("#media-drop");
  document.addEventListener("dragover", (event) => {
    event.preventDefault();
    zone.classList.add("hover");
    $("#media-detail").textContent = "Drop files onto the visuals on the left";
  });
  document.addEventListener("dragleave", () => zone.classList.remove("hover"));
  document.addEventListener("drop", (event) => {
    event.preventDefault();
    zone.classList.remove("hover");
  });
}

function applyMediaStatus(media) {
  const zone = $("#media-drop");
  const detail = $("#media-detail");
  zone.classList.toggle("loaded", media.loaded);
  $("#media-icon").innerHTML = media.loaded && media.kind === "Video" ? icons.video : icons.photo;
  $("#media-name").textContent = media.loaded ? media.name : "No file loaded";
  $("#media-clear").disabled = !media.loaded;

  detail.classList.toggle("error", !!media.error);
  if (media.error)
    detail.textContent = media.error;
  else if (media.loaded)
    detail.textContent = media.width > 0 ? `${media.kind}, ${media.width} \u00d7 ${media.height}` : `${media.kind}, loading`;
  else
    detail.textContent = "Drag an image or video onto the visuals, or choose one.";
}

// ---------------------------------------------------------------------------
// Meters, status, OSC

function buildMeters() {
  const footer = $("#meters");
  const levels = info.sources.slice(1).map((name) => {
    const meter = el("div", "meter");
    const bar = el("div", "bar");
    const level = el("div", "level");
    bar.append(level);
    meter.append(bar, el("div", "label", name.replace(" Ramp", "").replace("Brightness", "Bright")));
    meter.title = name;
    footer.append(meter);
    return level;
  });

  backend.addEventListener("meters", (values) => {
    values.forEach((v, i) => { if (levels[i]) levels[i].style.height = `${Math.round(v * 100)}%`; });
  });
}

function applyStatus(status) {
  const port = $("#osc-port");
  if (document.activeElement !== port) port.value = status.oscPort;

  $("#osc-dot").className = "dot " + (status.oscConnected ? "ok" : "error");
  $("#osc-status").textContent = status.oscConnected ? "Listening" : "Port unavailable";
  $("#osc-last").textContent = status.lastOsc || "None yet";
  $("#popout-button").classList.toggle("on", status.popOut);
  if (status.media) applyMediaStatus(status.media);
}

function buildOscAddresses() {
  const list = $("#osc-addresses");
  for (const p of info.params) {
    list.append(el("code", "", `/lumen/${p.id}`), el("span", "", p.name));
  }

  const port = $("#osc-port");
  const apply = () => {
    const value = parseInt(port.value, 10);
    if (value > 0 && value < 65536) native.setOscPort(value).then(applyStatus);
  };
  port.addEventListener("change", apply);
  port.addEventListener("keydown", (event) => { if (event.key === "Enter") port.blur(); });
}

// ---------------------------------------------------------------------------
// Keyboard: the same shortcuts as the visuals window

document.addEventListener("keydown", (event) => {
  if (event.target.closest("input, select") || event.metaKey || event.ctrlKey) return;

  const actions = {
    " ": () => native.stepChoice("scene", 1),
    ArrowRight: () => native.stepChoice("scene", 1),
    ArrowLeft: () => native.stepChoice("scene", -1),
    ArrowUp: () => native.stepChoice("palette", 1),
    ArrowDown: () => native.stepChoice("palette", -1),
    p: () => native.stepChoice("palette", 1),
    r: () => native.randomise(),
    Escape: () => learning && setLearning(false),
  };

  const action = actions[event.key.length === 1 ? event.key.toLowerCase() : event.key];
  if (action) {
    event.preventDefault();
    action();
  }
});

// ---------------------------------------------------------------------------

function init() {
  $("#learn-button").innerHTML = icons.learn;
  $("#popout-button").innerHTML = icons.popout;
  $("#random-button").innerHTML = `${icons.shuffle}<span>Random Look</span>`;
  $("#random-button").title = "New random scene, palette and shape settings (R)";
  $$("[data-step]").forEach((button) => {
    button.innerHTML = Number(button.dataset.delta) < 0 ? icons.left : icons.right;
    button.onclick = () => native.stepChoice(button.dataset.step, Number(button.dataset.delta));
  });

  $$("#tabs button").forEach((tab) => {
    tab.onclick = () => {
      $$("#tabs button").forEach((t) => t.classList.toggle("selected", t === tab));
      $$(".page").forEach((page) => page.classList.toggle("selected", page.dataset.page === tab.dataset.page));
      $("#pages").scrollTop = 0;
    };
  });

  $$("[data-sliders]").forEach((card) => {
    for (const id of card.dataset.sliders.split(" ")) card.append(createSliderRow(id));
  });

  bindSelect($("#scene-select"), "scene");
  bindSelect($("#cycle-length"), "cycleLength");
  bindSegmented($("#cycle-mode"), "cycleMode", cycleLabels);
  bindSegmented($("#analyse-bus"), "analyseBus");
  buildPalettes();
  buildRoutes();
  buildMedia();
  buildMeters();
  buildOscAddresses();

  $("#random-button").onclick = () => native.randomise();
  $("#popout-button").onclick = () => native.togglePopOut();
  $("#learn-button").onclick = () => setLearning(!learning);
  $("#learn-start").onclick = () => setLearning(!learning);
  $("#learn-done").onclick = () => setLearning(false);

  backend.addEventListener("learn", applyLearnState);
  backend.addEventListener("status", applyStatus);
  native.requestState().then((state) => {
    applyLearnState(state.learn);
    applyStatus(state.status);
  });

  // No browser context menu ("Reload" etc.) inside a plugin.
  document.addEventListener("contextmenu", (event) => event.preventDefault());
}

init();
