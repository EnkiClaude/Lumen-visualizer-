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
   "learnCancel", "learnClear", "learnClearAll", "requestState", "chooseMedia", "clearMedia",
   "presetLoad", "presetStep", "presetSave", "presetDelete", "presetRefresh", "presetReveal",
   "clipAdd", "clipAddCurrent", "clipPlay", "clipStep", "clipRemove", "clipMove", "clipClear", "clipTransition",
   "setSyphon", "cueSetEnabled", "cueSetTarget", "recordToggle", "recordSettings", "recordReveal", "setRenderScale", "setFrameRate",
   "previewToggle", "mutate", "deckSetPreset", "deckGrab", "crossfadeGo", "setSidebarZoom", "mapSurfaceSelect", "mapSurfaceAdd", "mapSurfaceRemove", "mapSurfaceSet", "mapSplit", "mapSetEnabled", "mapEdit", "mapReset", "mapSetCurved", "mapAddPoints", "mapClearPoints",
   "macroAssign", "macroSet", "macroRemove", "macroRename",
   "shaderLoad", "shaderChoose", "shaderRetry", "shaderQuality", "shaderSetInput", "shaderLibrary", "shaderReveal",
   "gamepadEnable", "gamepadAdd", "gamepadRemove", "gamepadLearn", "gamepadReset", "gamepadSaveDefault", "gamepadSet", "logoChoose", "logoClear", "cymImageChoose", "cymImageClear", "overlaySetText", "routeAdd", "mediaRecenter",
   "chooseLayerB", "clearLayerB", "cameraList", "useCamera", "textCue", "tourSeen", "tourDone", "cymLightPreset", "flashingAsked", "setLimitFlashing"]
    .map((name) => [name, Juce.getNativeFunction(name)]));

// Shorter labels than the host-facing parameter names, where those are long.
const labels = {
  layerBOpacity: "Opacity",
  layerBZoom: "Zoom",
  layerBX: "Position X",
  layerBY: "Position Y",
  fallbackBpm: "Free BPM",
  onsetSensitivity: "Onset Sensitivity",
  colourCycle: "Colour Cycle",
  modelSpin: "Spin",
  modelSize: "Size",
  modelTilt: "Tilt",
  modelWobble: "Wobble",
  logoSize: "Size",
  logoOpacity: "Opacity",
  logoPulse: "Bass Pulse",
  textSize: "Size",
  textOpacity: "Opacity",
  textReact: "React",
  stepsGlide: "Glide",
  particleGravity: "Gravity",
  particleFlow: "Flow",
  particleViscosity: "Viscosity",
  particleSize: "Size",
  particlePush: "Audio Push",
  mediaOpacity: "Opacity",
  echoCurve: "Zoom Curve",
  echoWarp: "Warp",
  echoWarpSpeed: "Warp Speed",
  echoWarpSize: "Warp Size",
  echoDriftX: "Drift X",
  echoDriftY: "Drift Y",
  echoStretchX: "Stretch X",
  echoStretchY: "Stretch Y",
  echoCentreX: "Centre X",
  echoCentreY: "Centre Y",
  videoEcho: "Mirror Echo",
  videoEchoZoom: "Mirror Zoom",
  cornerTint: "Corner Tint",
  mediaZoom: "Zoom",
  mediaSpin: "Spin",
  mediaX: "Position X",
  mediaY: "Position Y",
  mediaWarp: "Warp",
  mediaTrails: "Trails",
  mediaBrightness: "Brightness",
  mediaSaturation: "Saturation",
  envAttack: "Attack",
  envDecay: "Decay",
};
// Cymatics: short names in its own sections ("Cymatics Wave Height" -> "Wave Height",
// "Light 2 Softness" -> "Softness").
Object.assign(labels, {
  cellGrowth: "Growth",
  cellNutrients: "Nutrients",
  cellDrift: "Drift",
  cellAudio: "Sound",
  cellGlow: "Glow",
  cymMix: "Membrane / Faraday",
  cymManualHz: "Frequency",
  cymReflect: "Reflectivity",
  cymLiquidHue: "Liquid Hue",
  cymLiquidTone: "Liquid Brightness",
  cymSpin: "Rotation",
  cymTilt: "Camera Tilt",
});
const cycleLabels = ["Off", "Scenes", "Palettes", "Both", "All"];
const nameOf = (id) => labels[id]
  ?? (/^fx\dAmt$/.test(id) ? "Amount" : /^fx\dDepth$/.test(id) ? "Reaction" : null)
  ?? (/^lfo\dPhase$/.test(id) ? "Phase" : /^lfo\dHz$/.test(id) ? "Rate" : /Depth$/.test(id) && !/^fx/.test(id) ? "Depth" : null)
  ?? (/^cymL\d/.test(id) ? paramInfo[id]?.name.replace(/^Light \d /, "") : null)
  ?? (/^cym/.test(id) ? paramInfo[id]?.name.replace(/^Cymatics /, "") : null)
  ?? paramInfo[id]?.name ?? id;

const icons = {
  logo: `<svg viewBox="0 0 26 26"><path fill="currentColor" d="M13 1c.6 6.6 5.4 11.4 12 12-6.6.6-11.4 5.4-12 12-.6-6.6-5.4-11.4-12-12 6.6-.6 11.4-5.4 12-12z"/><circle cx="13" cy="13" r="2.2" fill="#fff"/></svg>`,
  search: `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"><circle cx="7" cy="7" r="5"/><path d="m11 11 3.5 3.5"/></svg>`,
  learn: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6"><circle cx="10" cy="10" r="7.5"/><circle cx="6.5" cy="9" r=".9" fill="currentColor" stroke="none"/><circle cx="13.5" cy="9" r=".9" fill="currentColor" stroke="none"/><circle cx="8" cy="12.5" r=".9" fill="currentColor" stroke="none"/><circle cx="12" cy="12.5" r=".9" fill="currentColor" stroke="none"/><circle cx="10" cy="7" r=".9" fill="currentColor" stroke="none"/></svg>`,
  popout: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><rect x="2.5" y="4.5" width="12" height="11" rx="2"/><path d="M11 2.5h6.5V9M17.5 2.5 10 10"/></svg>`,
  shuffle: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"><path d="M2.5 6h3c4 0 5 8 9 8h3M2.5 14h3c1.6 0 2.7-1.3 3.6-3M11 7c.9-.6 2-1 3.5-1h3M15.5 3.5 18 6l-2.5 2.5M15.5 11.5 18 14l-2.5 2.5"/></svg>`,
  left: `<svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="M7.5 2 3.5 6l4 4"/></svg>`,
  photo: `<svg viewBox="0 0 30 30" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><rect x="3" y="5" width="24" height="20" rx="3"/><circle cx="10.5" cy="11.5" r="2.2"/><path d="M3.5 21.5 11 15l5 4.5 4-3.5 6.5 5.5"/></svg>`,
  model: `<svg viewBox="0 0 30 30" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><path d="M15 3.5 25.5 9.5v11L15 26.5 4.5 20.5v-11z"/><path d="M4.5 9.5 15 15.5l10.5-6M15 15.5v11"/></svg>`,
  video: `<svg viewBox="0 0 30 30" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><rect x="3" y="6" width="18" height="18" rx="3"/><path d="M21 12.5 27 9v12l-6-3.5z"/></svg>`,
  eye: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M1.8 10S4.8 4.5 10 4.5 18.2 10 18.2 10 15.2 15.5 10 15.5 1.8 10 1.8 10z"/><circle cx="10" cy="10" r="2.6"/></svg>`,
  eyeOff: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M1.8 10S4.8 4.5 10 4.5c1.6 0 3 .5 4.2 1.3M18.2 10s-3 5.5-8.2 5.5c-1.6 0-3-.5-4.2-1.3M3 17 17 3"/></svg>`,
  record: `<svg viewBox="0 0 20 20"><circle cx="10" cy="10" r="5.5" fill="currentColor"/></svg>`,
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

// The Cymatics Custom Image light: each light's picture row, and the picture's proportions (0: none).
const cymImageRows = [];
let cymImageAspect = 0;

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
  const sign = bipolar && start < 0 && value > 0.0049 ? "+" : "";   // only for settings that go negative
  return sign + value.toFixed(digits) + (label ? ` ${label}` : "");
}

function createSliderRow(id, { bipolar = false, label } = {}) {
  const state = Juce.getSliderState(id);
  const row = el("div", "slider-row");
  row.dataset.param = id;

  const name = el("span", "name");
  name.append(el("span", "", label ?? nameOf(id)));
  const badge = el("span", "badge");
  badge.hidden = true;
  name.append(badge);

  const slider = el("div", "slider" + (bipolar ? " bipolar" : ""));
  const track = el("div", "track");
  const fill = el("div", "fill");
  const thumb = el("div", "thumb");
  track.append(fill);
  slider.append(track, thumb);

  // Live modulation: the groove lit from the set value to where modulation has put it, and a
  // marker there (styled in style.css).
  const modBand = el("div", "mod-band");
  const modDot = el("div", "mod-dot");
  track.append(modBand);
  slider.append(modDot);
  row.modulation = { band: modBand, dot: modDot, state, shown: false };

  const value = el("span", "value");
  row.append(name, slider, value);

  const render = () => {
    const v = Math.min(1, Math.max(0, state.getNormalisedValue()));
    const from = bipolar ? Math.min(v, 0.5) : 0;
    const to = bipolar ? Math.max(v, 0.5) : v;
    fill.style.left = `${from * 100}%`;
    fill.style.width = `${(to - from) * 100}%`;
    thumb.style.left = `${v * 100}%`;
    value.textContent = row.formatValue ? row.formatValue(v) : formatValue(state, bipolar);
  };
  row.render = render;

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

// Scenes as a fanned deck of preview cards; the current one sits in front.
function buildSceneDeck() {
  const deck = $("#scene-deck");
  const state = Juce.getComboBoxState("scene");
  let cards = [];

  bindChoice("scene", (index, choices) => {
    if (cards.length !== choices.length) {
      cards = choices.map((name, i) => {
        const card = el("button", "deck-card");
        card.style.backgroundImage = `url(scene-${i}.jpg)`;
        card.title = name;
        card.onclick = () => state.setChoiceIndex(i);
        return card;
      });
      deck.replaceChildren(...cards);
      $("#scene-count").textContent = choices.length;
    }

    const n = cards.length;
    cards.forEach((card, i) => {
      let offset = i - index;   // the deck wraps around
      if (offset > n / 2) offset -= n;
      if (offset < -n / 2) offset += n;
      const distance = Math.abs(offset);

      card.style.transform = `translateX(${offset * 76}px) translateZ(${-distance * 80}px) rotateY(${-offset * 24}deg)`;
      card.style.zIndex = String(10 - distance);
      card.style.opacity = distance > 2 ? "0" : "1";
      card.style.pointerEvents = distance > 2 ? "none" : "";
      card.classList.toggle("current", i === index);
    });

    $("#scene-name").textContent = choices[index] ?? "";
    $("#scene-index").textContent = `${String(index + 1).padStart(2, "0")} / ${String(n).padStart(2, "0")}`;
  });

  // Scroll or swipe over the deck to flip through it.
  let travel = 0;
  deck.addEventListener("wheel", (event) => {
    event.preventDefault();
    travel += Math.abs(event.deltaX) > Math.abs(event.deltaY) ? event.deltaX : event.deltaY;
    if (Math.abs(travel) > 40) {
      native.stepChoice("scene", Math.sign(travel));
      travel = 0;
    }
  }, { passive: false });
}

// All scenes as a grid of thumbnails: click one to go straight to it.
const sceneGroups = [["Patterns", 0, 7], ["3D Worlds", 7, 13], ["Simulation", 13, 99]];   // [label, first, end)

function buildSceneGrid() {
  const grid = $("#scene-grid");
  const toggle = $("#scene-grid-toggle");
  const state = Juce.getComboBoxState("scene");
  let tiles = [];

  let shown = true;
  try { shown = localStorage.getItem("lumen.sceneGrid") !== "hidden"; } catch { /* not available */ }
  const applyShown = () => {
    grid.hidden = !shown;
    toggle.textContent = shown ? "Hide All Scenes" : "Show All Scenes";
  };
  toggle.onclick = () => {
    shown = !shown;
    applyShown();
    try { localStorage.setItem("lumen.sceneGrid", shown ? "shown" : "hidden"); } catch { /* not available */ }
  };
  applyShown();

  bindChoice("scene", (index, choices) => {
    if (tiles.length !== choices.length) {
      grid.replaceChildren();
      tiles = choices.map((name, i) => {
        const tile = el("button", "scene-tile");
        const thumb = el("div", "thumb");
        thumb.style.backgroundImage = `url(scene-${i}.jpg)`;
        const label = el("span", "label");
        label.textContent = name;
        tile.append(thumb, label);
        tile.title = i < 10 ? `${name} (key ${(i + 1) % 10})` : name;
        tile.onclick = () => state.setChoiceIndex(i);
        return tile;
      });

      for (const [label, first, end] of sceneGroups) {
        const group = tiles.slice(first, end);
        if (group.length === 0) continue;
        const tilesBox = el("div", "scene-tiles");
        tilesBox.append(...group);
        grid.append(el("div", "scene-group", label), tilesBox);
      }
    }
    tiles.forEach((tile, i) => tile.classList.toggle("current", i === index));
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

  for (let slot = 1; slot <= info.numModSlots; ++slot) {
    const route = el("div", "route");
    const head = el("div", "route-head");
    const source = el("select");
    const destination = el("select");
    head.append(el("span", "route-number", String(slot)), source, el("span", "arrow", "&rarr;"), destination, bothWaysButton(slot));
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
  bindSelect($("#media-blend"), "mediaBlend");
  bindSegmented($("#media-fit"), "mediaFit");
  bindSelect($("#media-edges"), "mediaEdges");
  $("#media-recenter").onclick = () => native.mediaRecenter();

  // Settings centred on "as is" (the middle) show as bipolar sliders.
  const centred = new Set(["mediaZoom", "mediaSpin", "mediaX", "mediaY", "mediaBrightness", "mediaSaturation"]);
  for (const id of ["mediaOpacity", "mediaZoom", "mediaSpin", "mediaX", "mediaY", "mediaWarp", "mediaTrails", "mediaBrightness", "mediaSaturation"])
    $("#media-channel-sliders").append(createSliderRow(id, { bipolar: centred.has(id) }));
  bindSelect($("#media-rotate"), "mediaRotate");
  bindSegmented($("#model-style"), "modelStyle");
  buildLayers();

  $("#media-icon").innerHTML = icons.photo;
  $("#media-choose").onclick = () => native.chooseMedia();
  $("#media-clear").onclick = () => native.clearMedia();

  // Layer B
  $("#layerb-icon").innerHTML = icons.photo;
  $("#layerb-choose").onclick = () => native.chooseLayerB();
  $("#layerb-clear").onclick = () => native.clearLayerB();
  bindSelect($("#layerb-blend"), "layerBBlend");
  const centredB = new Set(["layerBZoom", "layerBX", "layerBY"]);
  for (const id of ["layerBOpacity", "layerBZoom", "layerBX", "layerBY"])
    $("#layerb-sliders").append(createSliderRow(id, { bipolar: centredB.has(id) }));

  // Cameras: listed when a menu is opened (one may have been plugged in since).
  for (const [select, layer] of [[$("#media-camera"), 0], [$("#layerb-camera"), 1]]) {
    select.append(new Option("None", ""));
    select.addEventListener("mousedown", refreshCameras);
    select.addEventListener("focus", refreshCameras);
    select.addEventListener("change", () => {
      if (select.value === "") {
        if (cameraOn[layer]) (layer === 0 ? native.clearMedia() : native.clearLayerB());
        return;
      }
      native.useCamera(layer, select.value);
    });
  }
  refreshCameras();

  // Files dropped on the web page can't be opened by path, so point people at the visuals.
  const zone = $("#media-drop");
  const isFileDrag = (event) => [...(event.dataTransfer?.types ?? [])].includes("Files");
  document.addEventListener("dragover", (event) => {
    event.preventDefault();
    if (!isFileDrag(event)) return;
    zone.classList.add("hover");
    $("#media-detail").textContent = "Drop files onto the visuals on the left";
  });
  document.addEventListener("dragleave", () => zone.classList.remove("hover"));
  document.addEventListener("drop", (event) => {
    event.preventDefault();
    zone.classList.remove("hover");
  });
}

// The camera menus: "None", then each camera; the one in use selected.
let cameras = [];
const cameraOn = ["", ""];

function refreshCameras() {
  native.cameraList().then((list) => {
    cameras = list ?? [];
    for (const [select, layer] of [[$("#media-camera"), 0], [$("#layerb-camera"), 1]]) {
      const wanted = cameraOn[layer];
      select.replaceChildren(new Option("None", ""), ...cameras.map((c) => new Option(c.name, c.id)));
      if (cameras.length === 0) {
        const none = new Option("No cameras found", "-");
        none.disabled = true;
        select.append(none);
      }
      select.value = wanted;
    }
  });
}

function showCamera(layer, id) {
  cameraOn[layer] = id || "";
  const select = layer === 0 ? $("#media-camera") : $("#layerb-camera");
  if (document.activeElement !== select && select.value !== cameraOn[layer]) {
    if (cameraOn[layer] && ![...select.options].some((o) => o.value === cameraOn[layer])) refreshCameras();
    select.value = cameraOn[layer];
  }
}

// A file the project uses that wasn't where it was (the project keeps it, so it can come back).
const missingText = "This file is missing: moved, renamed, or on a drive that isn't plugged in. Choose it again to point to it, or put it back and it loads by itself.";

function applyLayerBStatus(layer) {
  const zone = $("#layerb-drop");
  const detail = $("#layerb-detail");
  zone.classList.toggle("loaded", layer.loaded);
  $("#layerb-icon").innerHTML = layer.kind === "Video" || layer.kind === "Camera" ? icons.video : icons.photo;
  $("#layerb-name").textContent = layer.loading ? layer.loading : layer.loaded ? layer.name : "Empty";
  $("#layerb-clear").disabled = !layer.loaded && !layer.missing;
  showCamera(1, layer.camera);

  detail.classList.toggle("error", !!(layer.error || layer.missing));
  if (layer.missing) { $("#layerb-name").textContent = layer.missing; detail.textContent = missingText; }
  else if (layer.error) detail.textContent = layer.error;
  else if (layer.loading) detail.textContent = "Loading...";
  else if (layer.loaded) detail.textContent = layer.width > 0 ? `${layer.kind}, ${layer.width} \u00d7 ${layer.height}` : `${layer.kind}, starting`;
  else detail.textContent = "A second image, video or camera, mixed into the media.";
}

function applyMediaStatus(media) {
  showCamera(0, media.camera);
  const zone = $("#media-drop");
  const detail = $("#media-detail");
  const isModel = media.loaded && media.kind === "Model";
  zone.classList.toggle("loaded", media.loaded);
  $("#media-icon").innerHTML = isModel ? icons.model : media.loaded && media.kind === "Video" ? icons.video : icons.photo;
  $("#media-name").textContent = media.loading ? media.loading : media.loaded ? media.name : "No file loaded";
  $("#media-clear").disabled = !media.loaded && !media.missing;
  $("#model-section").hidden = !isModel;

  detail.classList.toggle("error", !!(media.error || media.missing));
  if (media.missing) {
    $("#media-name").textContent = media.missing;
    detail.textContent = missingText;
  } else if (media.error)
    detail.textContent = media.error;
  else if (media.loading)
    detail.textContent = "Loading 3D model...";
  else if (isModel)
    detail.textContent = `3D model, ${Number(media.triangles).toLocaleString("en-US")} triangles`;
  else if (media.loaded)
    detail.textContent = media.width > 0 ? `${media.kind}, ${media.width} \u00d7 ${media.height}` : `${media.kind}, loading`;
  else
    detail.textContent = "Drag an image, video or 3D model onto the visuals, or choose one.";
}

// ---------------------------------------------------------------------------
// Library: presets and the clip list

let library = { preset: { name: "", modified: false }, presets: [], clips: [], clipIndex: -1, launch: {} };
let launchBeats = 0;
let draggingClip = -1;
let armedDelete = "";   // a user preset's delete button asks once before deleting

function listItem(number, name, current) {
  const item = el("div", "list-item" + (current ? " current" : ""));
  if (number !== null) item.append(el("span", "item-number", String(number)));
  return item;
}

function renderPresets() {
  const { preset, presets } = library;
  $("#preset-name").textContent = preset.name || "No preset";
  const state = $("#preset-state");
  state.textContent = preset.modified ? "EDITED" : "SAVED";
  state.classList.toggle("edited", preset.modified);
  $("#preset-count").textContent = presets.length;

  const list = $("#preset-list");
  list.replaceChildren(...presets.map((entry, i) => {
    const item = listItem(i + 1, entry.name, entry.name === preset.name);
    item.append(el("span", "item-name", ""));
    $(".item-name", item).textContent = entry.name;
    if (library.launch.preset === entry.name) {
      item.classList.add("queued");
      item.append(el("span", "item-tag queued-tag", "Next"));
    }
    item.title = `Load "${entry.name}"`;
    item.onclick = () => native.presetLoad(entry.name);

    if (entry.factory) {
      item.append(el("span", "item-tag", "Built-in"));
    } else {
      const remove = el("button", "item-remove", armedDelete === entry.name ? "Delete?" : "&times;");
      remove.classList.toggle("confirm", armedDelete === entry.name);
      remove.title = "Delete this preset";
      remove.onclick = (event) => {
        event.stopPropagation();
        if (armedDelete === entry.name) {
          armedDelete = "";
          native.presetDelete(entry.name);
        } else {
          armedDelete = entry.name;
          renderPresets();
        }
      };
      item.append(remove);
    }
    return item;
  }));

  scrollIntoList(list, list.querySelector(".current"));
  updateSaveButton();
}

function updateSaveButton() {
  const name = $("#preset-save-name").value.trim();
  const existing = library.presets.find((p) => p.name.toLowerCase() === name.toLowerCase());
  $("#preset-save").textContent = existing && !existing.factory ? "Replace" : "Save";
  $("#preset-save").disabled = name.length === 0;
}

const clipIcons = { Model: () => icons.model, Video: () => icons.video, Image: () => icons.photo };

function renderClips() {
  const { clips, clipIndex } = library;
  $("#clip-count").textContent = clips.length || "";
  $("#clip-clear").disabled = clips.length === 0;
  $("#clip-prev").disabled = $("#clip-next").disabled = clips.length < 2;

  const list = $("#clip-list");
  if (clips.length === 0) {
    list.replaceChildren();
    if (!$("#clip-empty")) {
      const hint = el("div", "empty-hint", "No clips yet. Add images, videos or 3D models to switch between them by clicking, on the beat or from MIDI notes.");
      hint.id = "clip-empty";
      list.after(hint);
    }
    return;
  }
  $("#clip-empty")?.remove();

  list.replaceChildren(...clips.map((clip, i) => {
    const item = listItem(i + 1, clip.name, i === clipIndex);
    const icon = el("span", "item-icon", (clipIcons[clip.kind] ?? clipIcons.Image)());
    const name = el("span", "item-name");
    name.textContent = clip.name;
    item.append(icon, name);
    if (clip.missing) item.append(el("span", "item-tag missing", "Missing"));
    if (library.launch.clip === i) {
      item.classList.add("queued");
      item.append(el("span", "item-tag queued-tag", "Next"));
    }

    // Its own launch transition, or the one on the Perform tab
    const transition = el("select", "item-transition");
    transition.append(new Option("Default", "-1"), ...info.launchTransitions.map((name, t) => new Option(name, String(t))));
    transition.value = String(clip.transition ?? -1);
    transition.classList.toggle("own", (clip.transition ?? -1) >= 0);
    transition.title = "This clip's transition (Default: the Launch transition on the Perform tab)";
    for (const type of ["click", "pointerdown"]) transition.addEventListener(type, (event) => event.stopPropagation());
    transition.addEventListener("change", () => native.clipTransition(i, Number(transition.value)));
    item.append(transition);

    const remove = el("button", "item-remove", "&times;");
    remove.title = "Remove from the list";
    remove.onclick = (event) => { event.stopPropagation(); native.clipRemove(i); };
    item.append(remove);

    item.title = `Play clip ${i + 1}${i < 88 ? ` (MIDI note ${noteName(36 + i)})` : ""}`;
    item.onclick = () => { if (!suppressClick) native.clipPlay(i); };

    item.addEventListener("pointerdown", (event) => startClipDrag(event, item, i));
    return item;
  }));

  scrollIntoList(list, list.querySelector(".current"));
}

// Keeps an item visible inside its own list without scrolling the page.
function scrollIntoList(list, item) {
  if (!item) return;
  if (item.offsetTop < list.scrollTop) list.scrollTop = item.offsetTop;
  else if (item.offsetTop + item.offsetHeight > list.scrollTop + list.clientHeight)
    list.scrollTop = item.offsetTop + item.offsetHeight - list.clientHeight;
}

// Drag to reorder, with pointer events (HTML drag and drop is unreliable inside plugin web views).
let suppressClick = false;

function startClipDrag(event, item, from) {
  if (event.button !== 0 || event.target.closest(".item-remove")) return;
  const list = $("#clip-list");
  const startY = event.clientY;
  let to = -1;
  suppressClick = false;

  const clear = () => $$(".list-item", list).forEach((other) => other.classList.remove("drop-before", "drop-after"));

  const move = (e) => {
    if (draggingClip < 0) {
      if (Math.abs(e.clientY - startY) < 5) return;
      draggingClip = from;
      item.classList.add("dragging");
    }

    // Find the gap the pointer is nearest: before item n, or after the last one.
    const items = $$(".list-item", list);
    to = items.length;
    for (let n = 0; n < items.length; ++n) {
      const box = items[n].getBoundingClientRect();
      if (e.clientY < box.top + box.height / 2) { to = n; break; }
    }
    clear();
    if (to < items.length) items[to].classList.add("drop-before");
    else items[items.length - 1].classList.add("drop-after");

    // Scroll the list when dragging near its edges.
    const box = list.getBoundingClientRect();
    if (e.clientY < box.top + 16) list.scrollTop -= 8;
    if (e.clientY > box.bottom - 16) list.scrollTop += 8;
  };

  const end = () => {
    document.removeEventListener("pointermove", move);
    document.removeEventListener("pointerup", end);
    document.removeEventListener("pointercancel", end);
    clear();
    if (draggingClip >= 0) {
      suppressClick = true;   // the click that follows this pointerup isn't a "play"
      setTimeout(() => { suppressClick = false; }, 0);
      const target = to > from ? to - 1 : to;   // the clip leaves its old slot first
      draggingClip = -1;
      if (to >= 0 && target !== from) native.clipMove(from, target);
      else renderClips();
    }
  };

  document.addEventListener("pointermove", move);
  document.addEventListener("pointerup", end);
  document.addEventListener("pointercancel", end);
}

function noteName(note) {
  const names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  return names[note % 12] + (Math.floor(note / 12) - 2);   // MIDI 36 = C1 (Apple/Ableton naming)
}

function applyLibraryStatus(status) {
  const before = JSON.stringify(library);
  const { beats = 0, ...launch } = status.launch ?? {};
  launchBeats = beats;
  library = { preset: status.preset, presets: status.presets, clips: status.clips, clipIndex: status.clipIndex, launch };
  applyLaunchStatus();
  if (JSON.stringify(library) === before) return;

  if (!library.presets.some((p) => p.name === armedDelete)) armedDelete = "";
  renderPresets();
  if (draggingClip < 0) renderClips();
}

function buildLibrary() {
  $("#preset-prev").innerHTML = $("#clip-prev").innerHTML = icons.left;
  $("#preset-next").innerHTML = $("#clip-next").innerHTML = icons.right;
  $("#preset-prev").onclick = () => native.presetStep(-1);
  $("#preset-next").onclick = () => native.presetStep(1);
  $("#preset-reveal").onclick = () => native.presetReveal();

  const input = $("#preset-save-name");
  const error = $("#preset-error");
  const save = () => {
    const name = input.value.trim();
    if (!name) return;
    native.presetSave(name).then((result) => {
      error.textContent = result.ok ? "" : result.error;
      if (result.ok) input.value = "";
      updateSaveButton();
    });
  };
  $("#preset-save").onclick = save;
  input.addEventListener("input", () => { error.textContent = ""; updateSaveButton(); });
  input.addEventListener("keydown", (event) => {
    if (event.key === "Enter") save();
    if (event.key === "Escape") input.blur();
  });

  $("#clip-add").onclick = () => native.clipAdd();
  $("#clip-add-current").onclick = () => native.clipAddCurrent();
  $("#clip-clear").onclick = () => native.clipClear();
  $("#clip-prev").onclick = () => native.clipStep(-1);
  $("#clip-next").onclick = () => native.clipStep(1);
  bindSelect($("#clip-cycle"), "clipCycle");
  bindSegmented($("#clip-order"), "clipOrder");

  // A click anywhere else disarms a pending preset delete.
  document.addEventListener("click", (event) => {
    if (armedDelete && !event.target.closest(".item-remove")) {
      armedDelete = "";
      renderPresets();
    }
  });

  // Refresh the preset list when the tab opens, in case files were added in Finder.
  $("#tabs [data-page=library]").addEventListener("click", () => native.presetRefresh());

  renderPresets();
  renderClips();
}

function applySyphonStatus(syphon) {
  const toggle = $("#syphon-switch");
  toggle.disabled = !syphon.available;
  toggle.classList.toggle("on", syphon.available && syphon.enabled);
  toggle.setAttribute("aria-checked", String(syphon.available && syphon.enabled));

  const [dot, text] = !syphon.available ? ["dot", "Not included in this build"]
                    : !syphon.enabled   ? ["dot", "Off"]
                    : syphon.clients    ? ["dot ok", "Sending"]
                                        : ["dot", "Ready, no app receiving yet"];
  $("#syphon-dot").className = dot;
  $("#syphon-status").textContent = text;
  if (!syphon.available)
    $("#syphon-note").textContent = "Syphon output is macOS only, and the build script leaves it out if it fails to compile. See build-syphon.log in the Lumen folder.";
}

function buildSyphon() {
  const toggle = $("#syphon-switch");
  toggle.onclick = () => {
    const on = !toggle.classList.contains("on");
    toggle.classList.toggle("on", on);
    native.setSyphon(on);
  };
}

// ---------------------------------------------------------------------------
// Output: recording and OSC cues

let recordState = null;

const formatTime = (seconds) => `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;

function sendRecordSettings() {
  native.recordSettings(Number($("#record-size").value), Number($("#record-codec").value),
                        $("#record-audio").classList.contains("on")).then(applyStatus);
}

function buildRecording() {
  $("#record-button").innerHTML = icons.record;
  $("#record-size").replaceChildren(...info.recordSizes.map((name, i) => new Option(name, i)));
  $("#record-codec").replaceChildren(...info.recordCodecs.map((name, i) => new Option(name, i)));

  const toggle = () => native.recordToggle().then(applyStatus);
  $("#record-button").onclick = toggle;
  $("#record-big").onclick = toggle;
  $("#record-reveal").onclick = () => native.recordReveal();
  $("#record-size").addEventListener("change", sendRecordSettings);
  $("#record-codec").addEventListener("change", sendRecordSettings);
  $("#record-audio").onclick = () => {
    $("#record-audio").classList.toggle("on");
    sendRecordSettings();
  };
}

function applyRecordStatus(record) {
  recordState = record;
  const busy = record.recording || record.finishing;

  const big = $("#record-big");
  big.disabled = !record.available || record.finishing;
  big.classList.toggle("recording", record.recording);
  $("#record-label").textContent = record.recording ? `Stop  ${formatTime(record.seconds)}`
                                 : record.finishing ? "Saving..." : "Record";

  const tool = $("#record-button");
  tool.disabled = !record.available;
  tool.classList.toggle("recording", record.recording);
  tool.title = record.recording ? `Recording ${formatTime(record.seconds)}: click to stop` : "Record the visuals to a movie";

  const status = $("#record-status");
  status.classList.toggle("error", !!record.error && !busy);
  if (!record.available)
    status.textContent = "Recording needs macOS.";
  else if (record.waiting)
    status.textContent = "Waiting for the visuals to be on screen...";
  else if (record.recording)
    status.textContent = `${record.file}, ${record.width} × ${record.height}` + (record.dropped > 0 ? ", dropping frames" : "");
  else if (record.finishing)
    status.textContent = `Finishing ${record.file}`;
  else if (record.error)
    status.textContent = record.error;
  else if (record.saved)
    status.textContent = `Saved ${record.file}`;
  else
    status.textContent = "";

  for (const id of ["#record-size", "#record-codec"]) $(id).disabled = busy || !record.available;
  $("#record-audio").disabled = busy || !record.available;
  if (document.activeElement !== $("#record-size")) $("#record-size").value = String(record.size);
  if (document.activeElement !== $("#record-codec")) $("#record-codec").value = String(record.codec);
  $("#record-audio").classList.toggle("on", record.audio);
  $("#record-audio").setAttribute("aria-checked", String(record.audio));
  $("#record-folder").textContent = record.folder;
}

// ---------------------------------------------------------------------------
// Perform: pads, blackout and Mutate

const padDefs = [
  ["perfStrobe", "Strobe"], ["perfInvert", "Invert"], ["perfPunch", "Punch"],
  ["perfFreeze", "Freeze"], ["perfFlash", "Flash"],
];

// A button bound to an on/off setting. Momentary: on while pressed (Shift-click latches).
// Otherwise a toggle. It lights whenever the setting is on, however it was turned on.
function bindPerformButton(button, id, { momentary }) {
  const state = Juce.getSliderState(id);
  const set = (on) => {
    state.sliderDragStarted();
    state.setNormalisedValue(on ? 1 : 0);
    state.sliderDragEnded();
  };
  const render = () => button.classList.toggle("on", state.getNormalisedValue() > 0.5);
  state.valueChangedEvent.addListener(render);
  render();

  let latched = false, pressed = false;
  button.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    if (learning) { native.learnStart(id); return; }
    button.setPointerCapture(event.pointerId);
    if (!momentary) { set(state.getNormalisedValue() <= 0.5); return; }
    if (event.shiftKey) { latched = !latched; set(latched); return; }
    latched = false;
    pressed = true;
    set(true);
  });
  const release = () => {
    if (momentary && pressed && !latched) set(false);
    pressed = false;
  };
  button.addEventListener("pointerup", release);
  button.addEventListener("pointercancel", release);
  button.addEventListener("contextmenu", () => { if (learning) native.learnClear(id); });

  // Learn badges and the armed state come with the slider rows.
  if (!sliderRows.has(id)) sliderRows.set(id, []);
  sliderRows.get(id).push(button);
}

// ---------------------------------------------------------------------------
// Macros: eight knobs, each setting several settings over a range (Perform tab)

let macroState = { names: [], assignments: [], max: 48 };
let selectedMacro = 0;
const macroKnobs = [];

const arcPath = (from, to) => {   // an arc on the knob, angles in degrees from straight up
  const r = 19, c = 24;
  const point = (deg) => [c + r * Math.sin(deg * Math.PI / 180), c - r * Math.cos(deg * Math.PI / 180)];
  const [x1, y1] = point(from), [x2, y2] = point(to);
  return `M${x1.toFixed(2)} ${y1.toFixed(2)}A${r} ${r} 0 ${to - from > 180 ? 1 : 0} 1 ${x2.toFixed(2)} ${y2.toFixed(2)}`;
};

function createMacroKnob(index) {
  const id = `macro${index + 1}`;
  const state = Juce.getSliderState(id);
  const box = el("div", "macro");
  box.dataset.param = id;
  const knob = el("div", "knob");
  knob.innerHTML = `<svg viewBox="0 0 48 48"><path class="knob-track" d="${arcPath(-135, 135)}"/><path class="knob-fill"/><line class="knob-pointer" x1="24" y1="24" x2="24" y2="9"/></svg><span class="knob-readout"></span>`;
  const name = el("button", "macro-name");
  const count = el("span", "macro-count");
  const badge = el("span", "badge");   // its MIDI mapping, in MIDI Learn
  badge.hidden = true;
  box.append(knob, name, count, badge);

  const render = () => {
    const v = Math.min(1, Math.max(0, state.getNormalisedValue()));
    const angle = -135 + v * 270;
    $(".knob-fill", knob).setAttribute("d", v > 0.002 ? arcPath(-135, angle) : "");
    $(".knob-pointer", knob).setAttribute("transform", `rotate(${angle} 24 24)`);
    $(".knob-readout", knob).textContent = Math.round(v * 100);
  };
  state.valueChangedEvent.addListener(render);
  state.propertiesChangedEvent.addListener(render);
  render();

  let startY = 0, startValue = 0;
  knob.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    if (learning) { native.learnStart(id); return; }
    knob.setPointerCapture(event.pointerId);
    state.sliderDragStarted();
    startY = event.clientY;
    startValue = state.getNormalisedValue();
    selectMacro(index);
  });
  knob.addEventListener("pointermove", (event) => {
    if (!knob.hasPointerCapture(event.pointerId)) return;
    const speed = event.shiftKey ? 0.25 : 1;   // Shift for fine moves
    state.setNormalisedValue(Math.min(1, Math.max(0, startValue + (startY - event.clientY) / 160 * speed)));
    render();
  });
  const end = (event) => {
    if (!knob.hasPointerCapture(event.pointerId)) return;
    knob.releasePointerCapture(event.pointerId);
    state.sliderDragEnded();
  };
  knob.addEventListener("pointerup", end);
  knob.addEventListener("pointercancel", end);
  knob.addEventListener("dblclick", () => {
    state.sliderDragStarted();
    state.setNormalisedValue(0);
    state.sliderDragEnded();
    render();
  });
  knob.addEventListener("wheel", (event) => {
    event.preventDefault();
    state.sliderDragStarted();
    state.setNormalisedValue(Math.min(1, Math.max(0, state.getNormalisedValue() - Math.sign(event.deltaY) * 0.02)));
    state.sliderDragEnded();
    render();
  }, { passive: false });
  knob.addEventListener("contextmenu", () => { if (learning) native.learnClear(id); });

  name.onclick = () => selectMacro(index);
  knob.title = "Drag up or down (Shift for fine moves); double-click to go back to 0";

  if (!sliderRows.has(id)) sliderRows.set(id, []);
  sliderRows.get(id).push(box);   // MIDI Learn badges find it here
  macroKnobs.push({ box, name, count });
}

function selectMacro(index) {
  if (selectedMacro === index) return;
  selectedMacro = index;
  renderMacros();
}

const percentInput = (value, onChange, title) => {
  const input = el("input", "pad-number macro-percent");
  input.type = "number"; input.min = 0; input.max = 100; input.step = 1;
  input.value = Math.round(value * 100);
  input.title = title;
  input.addEventListener("change", () => onChange(Math.min(100, Math.max(0, Number(input.value) || 0)) / 100));
  return input;
};

function renderMacros() {
  const { names, assignments } = macroState;
  macroKnobs.forEach(({ box, name, count }, m) => {
    name.textContent = names[m] ?? `Macro ${m + 1}`;
    const n = assignments.filter((a) => a.macro === m).length;
    count.textContent = n ? `${n} setting${n === 1 ? "" : "s"}` : "";
    box.classList.toggle("selected", m === selectedMacro);
    box.classList.toggle("used", n > 0);
  });

  // The selected knob's settings
  const editor = $("#macro-editor");
  const head = el("div", "macro-editor-head");
  const rename = el("input", "macro-rename");
  rename.type = "text"; rename.maxLength = 24; rename.spellcheck = false;
  rename.value = names[selectedMacro] ?? "";
  rename.placeholder = `Macro ${selectedMacro + 1}`;
  rename.title = "Name this knob";
  rename.addEventListener("change", () => native.macroRename(selectedMacro, rename.value).then(applyMacroState));
  rename.addEventListener("keydown", (event) => { if (event.key === "Enter") rename.blur(); });
  head.append(rename, el("span", "macro-editor-hint", "From &rarr; To, in %"));

  const rows = assignments.filter((a) => a.macro === selectedMacro).map((a) => {
    const row = el("div", "macro-row");
    const target = el("span", "macro-target");
    target.textContent = info.destinations[a.destination] ?? "?";
    const update = (change) => native.macroSet(a.slot, { ...a, ...change }).then(applyMacroState);
    const remove = el("button", "map-surface-remove", "&times;");
    remove.title = "Stop this knob driving it";
    remove.onclick = () => native.macroRemove(a.slot).then(applyMacroState);
    row.append(target, percentInput(a.from, (from) => update({ from }), "Where it sits with the knob at 0"),
               el("span", "macro-arrow", "&rarr;"),
               percentInput(a.to, (to) => update({ to }), "Where it sits with the knob at full"), remove);
    return row;
  });

  // Add a setting: its range starts where it's set now, and swings halfway across.
  const add = el("select", "macro-add");
  add.append(new Option("Add setting…", ""));
  info.destinations.forEach((name, d) => { if (d > 0) add.append(new Option(name, String(d))); });
  add.disabled = assignments.length >= macroState.max;
  add.title = "A setting for this knob to drive";
  add.addEventListener("change", () => {
    const destination = Number(add.value);
    if (!destination) return;
    const param = info.destinationParams[destination];
    const now = param && paramInfo[param] ? Juce.getSliderState(param).getNormalisedValue() : 0;
    const to = now < 0.5 ? Math.min(1, now + 0.5) : Math.max(0, now - 0.5);
    native.macroAssign(selectedMacro, destination, now, to).then(applyMacroState);
  });

  editor.replaceChildren(head, ...rows, add);
  if (!rows.length) add.before(el("div", "macro-empty", "Nothing yet: add a setting for this knob to drive."));
}

// Sliders driven by a macro say so.
function markMacroSliders() {
  for (const rows of sliderRows.values())
    for (const row of rows) row.querySelector?.(".macro-tag")?.remove();

  for (const a of macroState.assignments) {
    const param = info.destinationParams[a.destination];
    for (const row of sliderRows.get(param) ?? []) {
      const name = row.querySelector(".name");
      if (!name) continue;
      const tag = el("span", "macro-tag");
      tag.textContent = macroState.names[a.macro] ?? `Macro ${a.macro + 1}`;
      tag.title = "This setting follows a macro knob (Perform tab)";
      name.append(tag);
    }
  }
}

function applyMacroState(state) {
  if (!state) return;
  macroState = state;
  renderMacros();
  markMacroSliders();
}

function buildMacros() {
  const knobs = $("#macro-knobs");
  for (let m = 0; m < info.numMacros; ++m) {
    createMacroKnob(m);
    knobs.append(macroKnobs[m].box);
  }
  renderMacros();
}

// ---------------------------------------------------------------------------
// Custom shaders (ISF): three slots, quality, and what each costs

let shaderLibraryList = [];
let shaderStateNow = null;
const shaderCards = [];
const qualityTierNames = ["Low", "Medium", "High", "Ultra"];
const qualityTierScales = ["50%", "75%", "100%", "100%"];

function shaderOptions(select, current) {
  const options = [new Option("None", "")];
  const groups = [["Built-in", shaderLibraryList.filter((e) => e.builtIn)], ["Your shaders", shaderLibraryList.filter((e) => !e.builtIn)]];
  for (const [label, entries] of groups) {
    if (!entries.length) continue;
    const group = document.createElement("optgroup");
    group.label = label;
    for (const entry of entries) {
      const option = new Option(`${entry.name}  ·  ${entry.filter ? "filter" : "generator"}`, entry.id);
      option.title = entry.description;
      group.append(option);
    }
    options.push(group);
  }
  if (current.id && !shaderLibraryList.some((e) => e.id === current.id)) options.push(new Option(current.name, current.id));
  select.replaceChildren(...options);
  select.value = current.id ?? "";
}

function shaderInputControl(slot, input) {
  const row = el("div", "row shader-input");
  const label = el("span", "row-label");
  label.textContent = input.label;
  row.append(label);
  const send = (value) => native.shaderSetInput(slot, input.name, value).then(applyShaderState);
  const [v0, v1, v2] = input.value;

  if (input.type === "bool") {
    const toggle = el("button", "switch" + (v0 > 0.5 ? " on" : ""), "<span></span>");
    toggle.setAttribute("role", "switch");
    toggle.onclick = () => send([toggle.classList.contains("on") ? 0 : 1]);
    row.append(toggle);
  } else if (input.type === "event") {
    const button = el("button", "push small", "Trigger");
    button.onclick = () => { send([1]); setTimeout(() => send([0]), 120); };
    row.append(button);
  } else if (input.type === "long") {
    const select = el("select");
    input.values.forEach((value, i) => select.append(new Option(input.labels[i] ?? String(value), String(value))));
    select.value = String(Math.round(v0));
    select.addEventListener("change", () => send([Number(select.value)]));
    row.append(select);
  } else if (input.type === "color") {
    const picker = el("input", "shader-colour");
    picker.type = "color";
    const hex = (x) => Math.round(Math.min(1, Math.max(0, x)) * 255).toString(16).padStart(2, "0");
    picker.value = `#${hex(v0)}${hex(v1)}${hex(v2)}`;
    picker.addEventListener("change", () => {
      const n = parseInt(picker.value.slice(1), 16);
      send([(n >> 16 & 255) / 255, (n >> 8 & 255) / 255, (n & 255) / 255, input.value[3] ?? 1]);
    });
    row.append(picker);
  } else if (input.type === "point2D") {
    const xy = [v0, v1].map((value, k) => {
      const box = el("input", "pad-number");
      box.type = "number"; box.step = "any"; box.value = Number(value.toFixed(3));
      box.title = k ? "y" : "x";
      return box;
    });
    xy.forEach((box) => box.addEventListener("change", () => send([Number(xy[0].value) || 0, Number(xy[1].value) || 0])));
    row.append(...xy);
  } else {   // a float beyond the first four
    const range = el("input", "shader-range");
    range.type = "range";
    range.min = input.min[0]; range.max = input.max[0]; range.step = (input.max[0] - input.min[0]) / 200 || 0.01;
    range.value = v0;
    range.addEventListener("change", () => send([Number(range.value)]));
    row.append(range);
  }
  return row;
}

function buildShaderSlots() {
  const container = $("#shader-slots");
  for (let slot = 0; slot < info.numShaderSlots; ++slot) {
    const heading = el("h2", "", `<i class="dot-accent ${["pink", "amber", "green"][slot % 3]}"></i>Shader ${slot + 1}`);
    const card = el("div", "card shader-slot");
    const pick = el("div", "row shader-pick");
    const select = el("select", "shader-select");
    select.title = "The shader in this slot";
    select.addEventListener("change", () => native.shaderLoad(slot, select.value).then(applyShaderState));
    const file = el("button", "push small", "File&hellip;");
    file.title = "Load an ISF shader file from anywhere";
    file.onclick = () => native.shaderChoose(slot);
    pick.append(select, file);

    const status = el("div", "shader-status");
    const description = el("div", "shader-desc");
    const error = el("pre", "shader-error");
    const sliders = el("div", "shader-sliders");
    const mixRow = createSliderRow(info.shaderMixIds[slot], { label: "Mix" });
    const inputRows = info.shaderInputIds[slot].map((id, k) => createSliderRow(id, { label: "ABCD"[k] }));
    sliders.append(mixRow, ...inputRows);
    const blendRow = el("div", "row");
    blendRow.append(el("span", "row-label", "Blend"));
    const blend = el("select");
    bindSelect(blend, info.shaderBlendIds[slot]);
    blendRow.append(blend);
    const inputs = el("div", "shader-inputs");

    card.append(pick, status, description, error, sliders, blendRow, inputs);
    container.append(heading, card);
    shaderCards.push({ select, status, description, error, sliders, blendRow, inputs, inputRows, key: "" });
  }

  $("#shader-rescan").onclick = () => native.shaderLibrary().then((list) => { shaderLibraryList = list; renderShaders(true); });
  $("#shader-reveal").onclick = () => native.shaderReveal();
}

function renderShaders(force = false) {
  const state = shaderStateNow;
  if (!state) return;

  // Quality
  const quality = $("#shader-quality");
  if (!quality.children.length) {
    ["Auto", ...qualityTierNames].forEach((name, q) => {
      const button = el("button", "", name);
      button.onclick = () => native.shaderQuality(q).then(applyShaderState);
      quality.append(button);
    });
  }
  [...quality.children].forEach((b, q) => b.classList.toggle("selected", q === state.quality));
  const tier = state.quality === 0 ? state.autoTier : state.quality - 1;
  $("#shader-quality-note").textContent = state.quality === 0
    ? `Auto has chosen ${qualityTierNames[tier]}: shaders drawn at ${qualityTierScales[tier]}.`
    : `Shaders drawn at ${qualityTierScales[tier]}${tier === 3 ? ", with extra detail" : ""}.`;

  state.slots.forEach((slot, s) => {
    const card = shaderCards[s];
    const { gpuMs, tooHeavy, error, ...rest } = slot;
    const key = JSON.stringify(rest);
    if (force || key !== card.key) {
      card.key = key;
      shaderOptions(card.select, slot);
      const loaded = Boolean(slot.id);
      card.description.textContent = loaded ? slot.description || "" : "Choose a shader for this slot.";
      card.sliders.hidden = card.blendRow.hidden = !loaded;
      card.inputRows.forEach((row, k) => {
        const slider = slot.sliders?.[k];
        row.hidden = !slider;
        $(".name > span", row).textContent = slider?.label ?? "ABCD"[k];
        // The shader's own units: its range, not 0 to 1
        row.formatValue = slider ? (v) => {
          const real = slider.min + (slider.max - slider.min) * v;
          const span = Math.abs(slider.max - slider.min);
          return real.toFixed(span >= 20 ? 0 : span >= 2 ? 1 : span >= 0.2 ? 2 : 3);
        } : null;
        row.render?.();
      });
      card.inputs.replaceChildren(...(slot.inputs ?? []).map((input) => shaderInputControl(s, input)));
    }

    // Status: what it costs, or why it isn't drawn
    card.status.replaceChildren();
    if (slot.id) {
      card.status.append(el("span", "shader-kind", slot.filter ? "Filter" : "Generator"));
      if (tooHeavy) {
        card.status.append(el("span", "shader-cost heavy", "Switched off: too heavy for this computer"));
        const retry = el("button", "push small", "Retry");
        retry.onclick = () => native.shaderRetry(s).then(applyShaderState);
        card.status.append(retry);
      } else if (gpuMs > 0) {
        const level = gpuMs < 2.5 ? "light" : gpuMs < 6.5 ? "medium" : "heavy";
        card.status.append(el("span", `shader-cost ${level}`, `${level[0].toUpperCase() + level.slice(1)} · ${gpuMs.toFixed(1)} ms`));
      }
    }
    const problem = slot.loadError || error || (slot.missing ? `${slot.missing} is missing. The project remembers it: choose it again, or put it back and reopen the project.` : "");
    card.error.hidden = !problem;
    card.error.textContent = problem ?? "";
  });
}

function applyShaderState(state) {
  if (!state) return;
  shaderStateNow = state;
  renderShaders();
}

// Launches waiting for the beat: what's next, and how long to go.
function applyLaunchStatus() {
  const { preset, clip = -1, look, crossfade = -1 } = library.launch;
  const waiting = [];
  if (preset) waiting.push(`Preset \u201c${preset}\u201d`);
  if (clip >= 0) waiting.push(`Clip ${clip + 1}`);
  if (look) waiting.push(look);
  if (crossfade >= 0) waiting.push(crossfade === 0 ? "Go A" : "Go B");

  const box = $("#launch-waiting");
  box.classList.toggle("on", waiting.length > 0);
  const beats = Math.max(0, launchBeats);
  box.textContent = waiting.length ? `${waiting.join(", ")}: in ${beats < 0.95 ? "under a beat" : `${Math.round(beats)} beat${Math.round(beats) === 1 ? "" : "s"}`}` : "";

  $("#mutate-button").classList.toggle("queued", look === "Mutate");
  $("#go-a").classList.toggle("queued", crossfade === 0);
  $("#go-b").classList.toggle("queued", crossfade === 1);
}

function buildPerform() {
  bindSegmented($("#launch-quantize"), "launchQuantize", ["Off", "Beat", "Bar", "2 bars", "4 bars"]);
  bindSelect($("#launch-transition"), "launchTransition");
  bindSelect($("#launch-length"), "launchLength");

  const pads = $("#pads");
  for (const [id, label] of padDefs) {
    const pad = el("button", "pad");
    pad.dataset.param = id;
    pad.append(el("span", "pad-label", label), el("span", "badge"));
    $(".badge", pad).hidden = true;
    pads.append(pad);
    bindPerformButton(pad, id, { momentary: true });
  }
  bindSegmented($("#strobe-rate"), "strobeRate");
  $("#limit-flashing").onclick = () => native.setLimitFlashing(!$("#limit-flashing").classList.contains("on")).then(applyStatus);

  bindPerformButton($("#blackout"), "blackout", { momentary: false });
  $("#blackout-fade").append(createSliderRow("blackoutFade", { label: "Fade" }));

  buildCrossfader();
  buildMacros();

  $("#mutate-button").innerHTML = `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M2 11.5c3 0 4.2-7 7.5-7H13M11 2.5l2 2-2 2M2 4.5c1.4 0 2.4 1 3.2 2.3M8.3 9.2c.8 1.4 1.8 2.3 4.7 2.3M11 9.5l2 2-2 2"/></svg><span>Mutate</span>`;
  $("#mutate-button").onclick = () => native.mutate();
}

function buildCrossfader() {
  for (const deck of $$(".xdeck")) {
    const index = Number(deck.dataset.deck);
    const select = $(".xdeck-select", deck);
    select.addEventListener("change", () => native.deckSetPreset(index, select.value).then(applyStatus));
    $(".xdeck-grab", deck).onclick = () => native.deckGrab(index).then(applyStatus);
  }

  const row = createSliderRow("crossfade", { label: "A" });
  row.append(el("span", "xfade-end", "B"));
  $("#xfader").append(row);

  bindSelect($("#crossfade-time"), "crossfadeTime");
  $("#go-a").onclick = () => native.crossfadeGo(0);
  $("#go-b").onclick = () => native.crossfadeGo(1);
}

// Each deck's menu: Empty, the grabbed look if there is one, then the presets.
function applyDeckStatus(status) {
  const names = (status.presets ?? []).map((p) => p.name);

  for (const deck of $$(".xdeck")) {
    const select = $(".xdeck-select", deck);
    const name = status.decks[Number(deck.dataset.deck)] ?? "";
    const key = JSON.stringify([names, name]);

    if (select.dataset.key !== key) {
      select.dataset.key = key;
      const options = [new Option("Empty", "")];
      if (name && !names.includes(name)) options.push(new Option(name, name));
      names.forEach((n) => options.push(new Option(n, n)));
      select.replaceChildren(...options);
    }
    if (document.activeElement !== select) select.value = name;
    deck.classList.toggle("loaded", name !== "");
  }
}

// ---------------------------------------------------------------------------
// Game controller: the mapping editor

let padState = null;
const padModesFor = (input) => (info.gamepadInputs[input]?.axis ? [5, 6] : [0, 1, 2, 3, 4]);   // axes: Absolute, Relative

function padInputName(input) {
  const names = info.gamepadInputs[input];
  return padState?.family === "playStation" ? names.ps : names.xbox;
}

// The target menu, built once: actions, then every setting by group.
let padTargetOptions = null;
function padTargetMenu() {
  if (!padTargetOptions) {
    const groups = new Map([["Actions", info.gamepadActions.map((a) => [`action:${a.id}`, a.name])]]);
    for (const p of info.params) {
      if (/^lfo\dBipolar$/.test(p.id)) continue;
      const group = groupOf(p.id);
      if (!groups.has(group)) groups.set(group, []);
      groups.get(group).push([p.id, p.name]);
    }
    padTargetOptions = groups;
  }

  const select = el("select", "pad-target");
  select.append(new Option("Choose\u2026", ""));
  for (const [group, entries] of padTargetOptions) {
    const optgroup = document.createElement("optgroup");
    optgroup.label = group;
    entries.forEach(([value, label]) => optgroup.append(new Option(label, value)));
    select.append(optgroup);
  }
  return select;
}

function padNumber(value, onChange, title) {
  const input = el("input", "pad-number");
  input.type = "number";
  input.min = 0; input.max = 1; input.step = 0.05;
  input.value = Number(value).toFixed(2);
  input.title = title;
  input.addEventListener("change", () => onChange(Math.min(1, Math.max(0, Number(input.value) || 0))));
  return input;
}

function renderPadMappings() {
  const list = $("#pad-maps");
  list.replaceChildren();

  padState.mappings.forEach((m, index) => {
    const row = el("div", "pad-map");
    row.dataset.input = m.input;
    const send = (changes) => native.gamepadSet(index, { ...m, ...changes }).then(applyPadState);

    // Line 1: input (click to learn) -> target, remove
    const head = el("div", "pad-map-head");
    const input = el("button", "pad-input", padState.learning === index ? "Press\u2026" : padInputName(m.input));
    input.title = "Click, then press or move the button, stick or trigger to use";
    input.classList.toggle("learning", padState.learning === index);
    input.onclick = () => native.gamepadLearn(padState.learning === index ? -1 : index).then(applyPadState);

    const target = padTargetMenu();
    target.value = m.target;
    target.addEventListener("change", () => send({ target: target.value }));

    const remove = el("button", "pad-remove", "&times;");
    remove.title = "Remove this mapping";
    remove.onclick = () => native.gamepadRemove(index).then(applyPadState);
    head.append(input, el("span", "arrow", "&rarr;"), target, remove);
    row.append(head);

    // Line 2: how it acts (actions just fire on a press)
    const isAction = m.target.startsWith("action:");
    const axis = info.gamepadInputs[m.input]?.axis;
    if (m.target && !isAction) {
      const opts = el("div", "pad-map-opts");
      const mode = el("select", "pad-mode");
      padModesFor(m.input).forEach((i) => mode.append(new Option(info.gamepadModes[i], i)));
      if (axis) [0, 1, 2, 3, 4].forEach((i) => mode.append(new Option(`${info.gamepadModes[i]} (as a button)`, i)));
      mode.value = String(m.mode);
      mode.addEventListener("change", () => send({ mode: Number(mode.value) }));
      opts.append(mode);

      const relative = m.mode === 6, step = m.mode === 3 || m.mode === 4;
      if (relative || step) {
        const amount = el("input", "pad-amount");
        amount.type = "range"; amount.min = 0; amount.max = 1; amount.step = 0.01;
        amount.value = m.amount;
        amount.title = relative ? "Speed" : "Step size (for sliders)";
        amount.addEventListener("change", () => send({ amount: Number(amount.value) }));
        opts.append(el("span", "pad-label", relative ? "Speed" : "Step"), amount);
      } else {
        opts.append(el("span", "pad-label", m.mode === 2 ? "To" : "Low"));
        if (m.mode !== 2) opts.append(padNumber(m.low, (v) => send({ low: v }), "The value at rest / released"), el("span", "pad-label", "High"));
        opts.append(padNumber(m.high, (v) => send({ high: v }), "The value when pressed / pushed all the way"));
      }

      if (axis && m.mode >= 5) {
        const invert = el("button", "pad-invert", "Invert");
        invert.classList.toggle("on", m.invert);
        invert.title = "Reverse the direction";
        invert.onclick = () => send({ invert: !m.invert });
        opts.append(invert);
      }
      row.append(opts);
    } else if (isAction) {
      row.append(el("div", "pad-map-note", axis ? "Fires when pushed most of the way" : "Fires on each press"));
    }

    list.append(row);
  });
}

function applyPadState(state) {
  const first = padState === null;
  const changed = first || state.change !== padState.change || state.family !== padState.family
                  || state.learning !== padState.learning;
  padState = state;

  $("#pad-enabled").classList.toggle("on", state.enabled);
  $("#pad-enabled").setAttribute("aria-checked", String(state.enabled));
  $("#pad-light").classList.toggle("on", state.connected);
  $("#pad-name").textContent = state.connected
    ? `${state.name}${state.family === "playStation" ? " (PlayStation)" : state.family === "xbox" ? " (Xbox)" : ""}`
    : "No controller connected";
  if (!state.connected) $("#pad-monitor").replaceChildren();

  const message = $("#pad-message");
  message.hidden = !state.message;
  message.textContent = state.message ?? "";

  if (changed) renderPadMappings();
}

// Live: the inputs being pressed or moved, as chips, and their mappings lit.
function applyPadLive(active) {
  const set = new Set(active);
  $("#pad-monitor").replaceChildren(...active.map((i) => el("span", "pad-chip", padInputName(i))));
  for (const row of $$(".pad-map")) row.classList.toggle("live", set.has(Number(row.dataset.input)));
}

function buildGamepad() {
  $("#pad-enabled").onclick = () => native.gamepadEnable(!padState?.enabled).then(applyPadState);
  $("#pad-add").onclick = () => native.gamepadAdd().then((state) => {
    applyPadState(state);
    native.gamepadLearn(state.mappings.length - 1).then(applyPadState);   // ready for the new input
  });
  $("#pad-reset").onclick = () => native.gamepadReset().then(applyPadState);
  $("#pad-save").onclick = () => native.gamepadSaveDefault().then(applyPadState);
  backend.addEventListener("gamepad", applyPadState);
  backend.addEventListener("gamepadLive", applyPadLive);
}

// ---------------------------------------------------------------------------
// Sidebar size: everything scaled, kept crisp (a transform, so clicks and drags still line up).

const sidebarZooms = [90, 100, 115, 130, 150];
let sidebarZoom = 100;

function applySidebarZoom(percent) {
  sidebarZoom = percent;
  const z = percent / 100;
  const body = document.body.style;
  body.transformOrigin = "0 0";
  body.transform = z === 1 ? "" : `scale(${z})`;
  body.width = z === 1 ? "" : `${100 / z}%`;
  body.height = z === 1 ? "" : `${100 / z}%`;
  [...$("#sidebar-zoom").children].forEach((b) => b.classList.toggle("selected", Number(b.dataset.zoom) === percent));
}

function setSidebarZoom(percent) {
  const clamped = Math.min(160, Math.max(80, percent));
  applySidebarZoom(clamped);
  native.setSidebarZoom(clamped);
}

function buildSidebarZoom() {
  $("#sidebar-zoom").replaceChildren(...sidebarZooms.map((z) => {
    const button = el("button", "", `${z}%`);
    button.dataset.zoom = z;
    button.onclick = () => setSidebarZoom(z);
    return button;
  }));

  // Cmd/Ctrl + and - step through the sizes; 0 goes back to 100%.
  document.addEventListener("keydown", (event) => {
    if (!(event.metaKey || event.ctrlKey)) return;
    const at = sidebarZooms.indexOf(sidebarZoom);
    if (event.key === "=" || event.key === "+") setSidebarZoom(sidebarZooms[Math.min(sidebarZooms.length - 1, (at < 0 ? 1 : at) + 1)]);
    else if (event.key === "-") setSidebarZoom(sidebarZooms[Math.max(0, (at < 0 ? 1 : at) - 1)]);
    else if (event.key === "0") setSidebarZoom(100);
    else return;
    event.preventDefault();
  });
}

// ---------------------------------------------------------------------------
// Projection mapping surfaces: each shows the whole picture or a part of it.

const mapParts = [
  ["Whole picture", [0, 0, 1, 1]],
  ["Left half", [0, 0, 0.5, 1]], ["Right half", [0.5, 0, 0.5, 1]],
  ["Top half", [0, 0, 1, 0.5]], ["Bottom half", [0, 0.5, 1, 0.5]],
  ["Top left quarter", [0, 0, 0.5, 0.5]], ["Top right quarter", [0.5, 0, 0.5, 0.5]],
  ["Bottom left quarter", [0, 0.5, 0.5, 0.5]], ["Bottom right quarter", [0.5, 0.5, 0.5, 0.5]],
];
const sameArea = (a, b) => a.every((v, i) => Math.abs(v - b[i]) < 0.001);
let mapSurfacesKey = "";
let mapCustomOpen = -1;   // the surface whose custom area is being typed in

function renderMapSurfaces(mapping) {
  const key = JSON.stringify([mapping.surfaces, mapping.selected, mapCustomOpen]);
  if (key === mapSurfacesKey) return;
  mapSurfacesKey = key;

  const list = $("#map-surfaces");
  list.replaceChildren();
  const several = mapping.surfaces.length > 1;

  mapping.surfaces.forEach((surface, index) => {
    const row = el("div", "map-surface" + (index === mapping.selected ? " selected" : "") + (surface.visible ? "" : " hidden-surface")
                          + (surface.mask ? " mask" : ""));
    const name = el("button", "map-surface-name");
    name.textContent = surface.name ?? `Surface ${index + 1}`;
    name.title = surface.mask ? "Select this mask (its handles show on the stage)" : "Select this surface (its handles show on the stage)";
    name.onclick = () => native.mapSurfaceSelect(index).then(applyStatus);

    const shows = el("select", "map-surface-part");
    const preset = mapParts.findIndex(([, area]) => sameArea(area, surface.source));
    mapParts.forEach(([label], i) => shows.append(new Option(label, i)));
    shows.append(new Option(preset < 0 ? "Custom area" : "Custom area\u2026", "custom"));
    shows.value = preset >= 0 && mapCustomOpen !== index ? String(preset) : "custom";
    shows.title = "Which part of the picture this surface shows";
    shows.addEventListener("change", () => {
      if (shows.value === "custom") { mapCustomOpen = index; mapSurfacesKey = ""; renderMapSurfaces(mapping); return; }
      mapCustomOpen = -1;
      native.mapSurfaceSet(index, { source: mapParts[Number(shows.value)][1] }).then(applyStatus);
    });

    const eye = el("button", "map-surface-eye" + (surface.visible ? " on" : ""), surface.visible ? "On" : "Off");
    eye.title = surface.visible ? "Showing: click to switch this surface off" : "Off: click to show this surface";
    eye.onclick = () => native.mapSurfaceSet(index, { visible: !surface.visible }).then(applyStatus);

    const remove = el("button", "map-surface-remove", "&times;");
    remove.title = "Remove this surface";
    remove.disabled = !several;
    remove.onclick = () => native.mapSurfaceRemove(index).then(applyStatus);

    if (surface.mask) {
      const label = el("span", "map-surface-part mask-label", "Blacks out what it covers");
      row.append(name, label, eye, remove);
    } else {
      row.append(name, shows, eye, remove);
    }
    list.append(row);

    // A custom area: left, top, width and height as percentages of the picture.
    if (!surface.mask && (preset < 0 || mapCustomOpen === index)) {
      const area = el("div", "map-surface-area");
      const labels = ["Left", "Top", "Width", "Height"];
      const inputs = surface.source.map((v, i) => {
        const input = el("input", "pad-number");
        input.type = "number"; input.min = 0; input.max = 100; input.step = 1;
        input.value = Math.round(v * 100);
        input.title = `${labels[i]} (% of the picture)`;
        input.addEventListener("change", () => {
          const values = inputs.map((x) => Math.min(100, Math.max(0, Number(x.value) || 0)) / 100);
          native.mapSurfaceSet(index, { source: values }).then(applyStatus);
        });
        area.append(el("span", "pad-label", labels[i]), input);
        return input;
      });
      list.append(area);
    }
  });

  const pictures = mapping.surfaces.filter((s) => !s.mask).length;
  $("#map-surface-add").disabled = $("#map-mask-add").disabled = mapping.surfaces.length >= mapping.max;
  $("#map-split").disabled = pictures < 2;
  const selected = mapping.surfaces[mapping.selected];
  $("#map-selected-label").textContent = several && selected ? `${selected.name}:` : "";
  renderMapSoft(selected, mapping.selected);
}

// The selected surface's soft edges (a mask's feather): widths in % of the surface.
let mapSoftSides = false;

function renderMapSoft(surface, index) {
  const box = $("#map-soft");
  box.replaceChildren();
  if (!surface) return;

  const soft = surface.soft ?? [0, 0, 0, 0];
  const send = (change) => native.mapSurfaceSet(index, change).then(applyStatus);
  const percent = (value, onChange, title) => {
    const input = el("input", "pad-number");
    input.type = "number"; input.min = 0; input.max = 50; input.step = 1;
    input.value = Math.round(value * 100);
    input.title = title;
    input.addEventListener("change", () => onChange(Math.min(50, Math.max(0, Number(input.value) || 0)) / 100));
    return input;
  };
  const row = (label, ...controls) => {
    const r = el("div", "row map-soft-row");
    r.append(el("span", "row-label", label), ...controls);
    return r;
  };

  if (surface.mask) {
    box.append(row("Feather", percent(Math.max(...soft), (v) => send({ soft: [v, v, v, v] }), "A soft border, in % of the mask's size"), el("span", "map-unit", "%")));
    return;
  }

  const same = soft.every((v) => Math.abs(v - soft[0]) < 0.001);
  const sides = el("button", "push small" + (mapSoftSides || !same ? " on" : ""), "Each side");
  sides.title = "Set each side on its own (for the side that overlaps another projector)";
  sides.onclick = () => { mapSoftSides = !(mapSoftSides || !same); mapSurfacesKey = ""; renderMapSoft(surface, index); };

  if (mapSoftSides || !same) {
    const names = ["Left", "Right", "Top", "Bottom"];
    const inputs = el("div", "map-soft-sides");
    names.forEach((name, k) => {
      inputs.append(el("span", "pad-label", name), percent(soft[k], (v) => {
        const next = [...soft];
        next[k] = v;
        send({ soft: next });
      }, `${name} edge, in % of the surface`));
    });
    box.append(row("Soft edges", sides), inputs);
  } else {
    box.append(row("Soft edges", percent(soft[0], (v) => send({ soft: [v, v, v, v] }), "Fade to black toward every side, in % of the surface"), el("span", "map-unit", "%"), sides));
  }

  const curve = el("input", "pad-number");
  curve.type = "number"; curve.min = 0.3; curve.max = 4; curve.step = 0.1;
  curve.value = (surface.softCurve ?? 1).toFixed(1);
  curve.title = "How the fade falls off: 1 is even; raise it if the overlap of two projectors looks too bright";
  curve.addEventListener("change", () => send({ softCurve: Math.min(4, Math.max(0.3, Number(curve.value) || 1)) }));
  if (soft.some((v) => v > 0)) box.append(row("Curve", curve));
}

function buildDisplay() {
  const select = $("#render-scale");
  select.replaceChildren(...info.renderScales.map((name, i) => new Option(name, i)));
  select.addEventListener("change", () => native.setRenderScale(Number(select.value)).then(applyStatus));
  const mapSwitch = $("#map-enabled");
  mapSwitch.onclick = () => native.mapSetEnabled(!mapSwitch.classList.contains("on")).then(applyStatus);
  $("#map-edit").onclick = () => native.mapEdit(!$("#map-edit").classList.contains("on")).then(applyStatus);
  $("#map-reset").onclick = () => native.mapReset().then(applyStatus);
  $("#map-surface-add").onclick = () => native.mapSurfaceAdd(false).then(applyStatus);
  $("#map-mask-add").onclick = () => native.mapSurfaceAdd(true).then(applyStatus);
  $("#map-split").onclick = () => native.mapSplit().then(applyStatus);
  $("#map-curved").onclick = () => native.mapSetCurved(!$("#map-curved").classList.contains("on")).then(applyStatus);
  $("#map-add-points").onclick = () => native.mapAddPoints().then(applyStatus);
  $("#map-clear-points").onclick = () => native.mapClearPoints().then(applyStatus);

  const rate = $("#frame-rate");
  rate.replaceChildren(...info.frameRates.map((name, i) => new Option(name, i)));
  rate.addEventListener("change", () => native.setFrameRate(Number(rate.value)).then(applyStatus));
  $("#stage-button").onclick = () => native.togglePopOut();
}

function applyRenderStatus(render, popOut) {
  const select = $("#render-scale");
  if (document.activeElement !== select) select.value = String(render.scale);
  if (document.activeElement !== $("#frame-rate")) $("#frame-rate").value = String(render.frameRate);
  $("#render-status").textContent = render.width > 0
    ? `${render.auto > 0 ? `Auto ${render.auto}%${render.detail < 100 ? `, simulation ${render.detail}%` : ""}: ` : ""}${render.width} \u00d7 ${render.height}, ${render.fps} fps${popOut ? " (stage window)" : ""}`
    : "Visuals not on screen";
  $("#stage-button").innerHTML = `${icons.popout}<span>${popOut ? "Close Stage Window" : "Open Stage Window"}</span>`;
}

// Overlays: logo and text drawn into the output

// A route's "both ways" toggle: swing the setting down as well as up around where it's set.
function bothWaysButton(slot) {
  const button = el("button", "both-ways", "&plusmn;");
  button.title = "Both ways: swing this setting up and down around where it's set, rather than only up";
  button.setAttribute("role", "switch");
  bindShowSwitch(button, `mod${slot}Both`);
  return button;
}

function bindShowSwitch(button, id) {
  const state = Juce.getSliderState(id);
  const render = () => {
    const on = state.getNormalisedValue() > 0.5;
    button.classList.toggle("on", on);
    button.setAttribute("aria-checked", String(on));
  };
  state.valueChangedEvent.addListener(render);
  render();
  button.onclick = () => {
    state.sliderDragStarted();
    state.setNormalisedValue(button.classList.contains("on") ? 0 : 1);
    state.sliderDragEnded();
    render();
  };
}

let textTimer = 0;

function sendOverlayText() {
  clearTimeout(textTimer);
  textTimer = setTimeout(() => {
    textTimer = 0;
    native.overlaySetText($("#overlay-text").value, $("#overlay-font").value,
                          $("#overlay-bold").classList.contains("on"), $("#overlay-shadow").classList.contains("on"),
                          $("#overlay-colour").value).then(applyStatus);
  }, 250);   // re-drawn at most a few times a second while typing
}

function buildOverlays() {
  $$("[data-show]").forEach((button) => bindShowSwitch(button, button.dataset.show));
  bindSelect($("#logo-position"), "logoPosition");
  bindSelect($("#text-position"), "textPosition");
  bindSelect($("#text-motion"), "textMotion");
  bindSelect($("#text-colour-mode"), "textColour");
  bindSelect($("#text-advance"), "textAdvance");
  $("#text-cue-prev").onclick = () => native.textCue(-1);
  $("#text-cue-next").onclick = () => native.textCue(1);
  $("#logo-choose").onclick = () => native.logoChoose();
  $("#logo-clear").onclick = () => native.logoClear().then(applyStatus);

  const font = $("#overlay-font");
  font.replaceChildren(...info.fonts.map((name) => new Option(name, name)));
  for (const toggle of [$("#overlay-bold"), $("#overlay-shadow")]) {
    toggle.onclick = () => { toggle.classList.toggle("on"); sendOverlayText(); };
  }
  $("#overlay-text").addEventListener("input", sendOverlayText);
  font.addEventListener("change", sendOverlayText);
  $("#overlay-colour").addEventListener("input", sendOverlayText);

  $("#preview-button").onclick = () => native.previewToggle().then(applyStatus);
}

function applyOverlayStatus(overlay, previewPaused) {
  const cues = Math.max(1, overlay.cues ?? 1);
  $("#text-cue-label").textContent = `Cue ${(overlay.cue ?? 0) + 1} of ${cues}`;
  $("#text-cue-prev").disabled = cues < 2;
  $("#text-cue-next").disabled = cues < 2;
  $("#overlay-colour").hidden = (overlay.colourMode ?? 0) !== 0;

  $("#logo-name").textContent = overlay.logoMissing ? `Missing: ${overlay.logoMissing}` : overlay.logoError || (overlay.logo ? `${overlay.logo}, ${overlay.logoWidth} \u00d7 ${overlay.logoHeight}` : "No logo");
  $("#logo-name").classList.toggle("error", !!(overlay.logoError || overlay.logoMissing));
  $("#logo-name").title = overlay.logoMissing ? missingText : "";
  $("#logo-clear").disabled = !overlay.logo && !overlay.logoMissing;

  const editing = document.activeElement;
  if (editing !== $("#overlay-text") && !textTimer) $("#overlay-text").value = overlay.text;
  const font = $("#overlay-font");
  if (editing !== font) {
    if (![...font.options].some((o) => o.value === overlay.font)) font.append(new Option(overlay.font, overlay.font));
    font.value = overlay.font;
  }
  if (editing !== $("#overlay-colour")) $("#overlay-colour").value = overlay.colour;
  $("#overlay-bold").classList.toggle("on", overlay.bold);
  $("#overlay-shadow").classList.toggle("on", overlay.shadow);

  const preview = $("#preview-button");
  preview.innerHTML = previewPaused ? icons.eyeOff : icons.eye;
  preview.classList.toggle("on", previewPaused);
  preview.title = previewPaused ? "Resume the preview" : "Pause the preview here (the stage window keeps running)";
}

function buildCues() {
  const toggle = $("#cue-switch");
  toggle.onclick = () => {
    const on = !toggle.classList.contains("on");
    toggle.classList.toggle("on", on);
    native.cueSetEnabled(on).then(applyStatus);
  };

  const host = $("#cue-host");
  const port = $("#cue-port");
  const apply = () => {
    const value = parseInt(port.value, 10);
    if (value > 0 && value < 65536 && host.value.trim()) native.cueSetTarget(host.value.trim(), value).then(applyStatus);
  };
  for (const field of [host, port]) {
    field.addEventListener("change", apply);
    field.addEventListener("keydown", (event) => { if (event.key === "Enter") field.blur(); });
  }

  const list = $("#cue-addresses");
  for (const name of info.cueNames) list.append(el("code", "", `/lumen/cue/${name}`), el("span", "", "float 0..1"));
  list.append(el("code", "", "/lumen/cues"), el("span", "", "all eight, in that order"));
  list.append(el("code", "", "/lumen/trigger/onset"), el("span", "", "1 on each hit"));
  list.append(el("code", "", "/lumen/trigger/beat"), el("span", "", "beat in the bar, 1, 2, 3, 4"));
  list.append(el("code", "", "/lumen/trigger/bar"), el("span", "", "bar number"));
}

function applyCueStatus(cues) {
  const toggle = $("#cue-switch");
  toggle.classList.toggle("on", cues.enabled);
  toggle.setAttribute("aria-checked", String(cues.enabled));
  if (document.activeElement !== $("#cue-host")) $("#cue-host").value = cues.host;
  if (document.activeElement !== $("#cue-port")) $("#cue-port").value = cues.port;

  const [dot, text] = !cues.enabled   ? ["dot", "Off"]
                    : cues.connected  ? ["dot ok", `Sending to ${cues.host}:${cues.port}`]
                                      : ["dot error", "Can't send to that address"];
  $("#cue-dot").className = dot;
  $("#cue-status").textContent = text;
}

// ---------------------------------------------------------------------------
// Modulators: LFOs, step sequencer, envelope, macros

const sourceIndex = (name) => info.sources.indexOf(name);
const scopes = [];   // { canvas, index, history }

function makeScope(canvas, source) {
  const scope = { canvas, index: sourceIndex(source) - 1, history: [] };
  scopes.push(scope);
  return scope;
}

function drawScopes(values) {
  const page = $("[data-page=modulators]");
  for (const scope of scopes) {
    scope.history.push(values[scope.index] ?? 0);
    if (scope.history.length > 120) scope.history.shift();
    if (!page.classList.contains("selected")) continue;

    const { canvas, history } = scope;
    const ratio = window.devicePixelRatio || 1;
    const w = canvas.clientWidth * ratio, h = canvas.clientHeight * ratio;
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }

    const g = canvas.getContext("2d");
    g.clearRect(0, 0, w, h);
    g.lineWidth = 1.5 * ratio;
    g.strokeStyle = "#6aa8ff";
    g.shadowColor = "rgba(61, 139, 255, 0.8)";
    g.shadowBlur = 6 * ratio;
    g.beginPath();
    history.forEach((v, i) => {
      const x = (i / 119) * (w - 6 * ratio);
      const y = h - 2 * ratio - v * (h - 4 * ratio);
      i === 0 ? g.moveTo(x, y) : g.lineTo(x, y);
    });
    g.stroke();

    const last = history[history.length - 1] ?? 0;   // the live value, as a dot
    g.fillStyle = "#fff";
    g.beginPath();
    g.arc(((history.length - 1) / 119) * (w - 6 * ratio), h - 2 * ratio - last * (h - 4 * ratio), 2.5 * ratio, 0, Math.PI * 2);
    g.fill();
  }
}

// The routes this source drives, each with its own amount slider, and a menu to add one.
function buildModRoutes(container, sourceName) {
  const source = sourceIndex(sourceName);
  const list = el("div", "mod-route-list");
  const add = el("select", "send-to");
  add.append(new Option("Send to\u2026", ""));
  info.destinations.forEach((name, i) => { if (i > 0) add.append(new Option(name, i)); });
  container.append(list, add);

  // One row per route slot, shown while that slot comes from this source.
  for (let n = 1; n <= info.numModSlots; ++n) {
    const src = Juce.getComboBoxState(`mod${n}Src`);
    const dst = Juce.getComboBoxState(`mod${n}Dst`);
    const row = el("div", "mod-route");
    const slider = createSliderRow(`mod${n}Amt`, { bipolar: true, label: "" });
    const remove = el("button", "mod-route-remove", "&times;");
    remove.title = "Remove this route";
    remove.onclick = () => src.setChoiceIndex(0);
    row.append(slider, bothWaysButton(n), remove);
    list.append(row);

    const render = () => {
      const used = src.getChoiceIndex() === source && dst.getChoiceIndex() > 0;
      row.hidden = !used;
      if (used) $(".name span", slider).textContent = info.destinations[dst.getChoiceIndex()];
    };
    src.valueChangedEvent.addListener(render);
    dst.valueChangedEvent.addListener(render);
    src.propertiesChangedEvent.addListener(render);
    dst.propertiesChangedEvent.addListener(render);
    render();
  }

  add.addEventListener("change", () => {
    const destination = Number(add.value);
    add.value = "";
    if (!destination) return;
    native.routeAdd(source, destination, 0.5).then((slot) => {
      if (slot < 0) add.title = "All routes are in use: free one on the Routes tab";
    });
  });
}

function buildLfos() {
  const container = $("#lfos");

  for (let n = 1; n <= 3; ++n) {
    const card = el("div", "card modulator" + (n > 1 ? " spaced" : ""));
    card.dataset.source = `LFO ${n}`;
    card.innerHTML = `
      <div class="mod-head"><span class="mod-title">LFO ${n}</span><canvas class="mod-scope"></canvas></div>
      <div class="row"><span class="row-label">Shape</span><select class="lfo-shape"></select></div>
      <div class="row"><span class="row-label">Timing</span><div class="segmented compact lfo-timing"></div></div>
      <div class="row lfo-div-row"><span class="row-label">Rate</span><select class="lfo-div"></select></div>
      <div class="lfo-hz-row"></div>
      <div class="lfo-phase-row"></div>
      <div class="lfo-depth-row"></div>
      <div class="mod-routes"></div>`;
    container.append(card);

    bindSelect($(".lfo-shape", card), `lfo${n}Shape`);
    bindSegmented($(".lfo-timing", card), `lfo${n}Timing`);
    bindSelect($(".lfo-div", card), `lfo${n}Div`);
    $(".lfo-hz-row", card).append(createSliderRow(`lfo${n}Hz`));
    $(".lfo-phase-row", card).append(createSliderRow(`lfo${n}Phase`));
    $(".lfo-depth-row", card).append(createSliderRow(`lfo${n}Depth`));

    // Synced LFOs pick a note length; free ones a rate in Hz.
    bindChoice(`lfo${n}Timing`, (index) => {
      $(".lfo-div-row", card).hidden = index !== 0;
      $(".lfo-hz-row", card).hidden = index === 0;
    });
  }
}

function buildSteps() {
  const container = $("#steps");
  const states = [];
  const bars = [];

  for (let i = 1; i <= info.maxSteps; ++i) {
    const state = Juce.getSliderState(`step${i}`);
    const bar = el("div", "step");
    const fill = el("div", "step-fill");
    bar.append(fill);
    bar.title = `Step ${i}`;
    container.append(bar);
    const render = () => { fill.style.height = `${Math.round(state.getNormalisedValue() * 100)}%`; };
    state.valueChangedEvent.addListener(render);
    render();
    states.push(state);
    bars.push(bar);
  }

  // Click or drag across the bars to draw the pattern.
  const setFromPointer = (event) => {
    for (let i = 0; i < bars.length; ++i) {
      const box = bars[i].getBoundingClientRect();
      if (event.clientX >= box.left && event.clientX < box.right + 2) {
        const value = Math.min(1, Math.max(0, (box.bottom - event.clientY) / box.height));
        states[i].sliderDragStarted();
        states[i].setNormalisedValue(value);
        states[i].sliderDragEnded();
        bars[i].firstChild.style.height = `${Math.round(value * 100)}%`;
      }
    }
  };
  container.addEventListener("pointerdown", (event) => {
    container.setPointerCapture(event.pointerId);
    setFromPointer(event);
  });
  container.addEventListener("pointermove", (event) => {
    if (container.hasPointerCapture(event.pointerId)) setFromPointer(event);
  });

  // Steps past the pattern's length are dimmed.
  bindSelect($("#steps-length"), "stepsLength");
  bindChoice("stepsLength", (index, choices) => {
    const length = Number(choices[index] ?? 8);
    bars.forEach((bar, i) => bar.classList.toggle("unused", i >= length));
  });
  bindSelect($("#steps-rate"), "stepsRate");
}

// Motion (the MilkDrop warp mesh) and Finish (its composite stage)
function buildMilkdropControls() {
  const centred = new Set(["echoCurve", "echoWarpSpeed", "echoWarpSize", "echoDriftX", "echoDriftY",
                           "echoStretchX", "echoStretchY", "echoCentreX", "echoCentreY", "videoEchoZoom"]);
  const add = (container, ids) => ids.forEach((id) => container.append(createSliderRow(id, { bipolar: centred.has(id) })));
  add($("#motion-sliders"), ["echoCurve", "echoWarp", "echoWarpSpeed", "echoWarpSize", "echoDriftX", "echoDriftY",
                             "echoStretchX", "echoStretchY", "echoCentreX", "echoCentreY"]);
  add($("#finish-sliders"), ["videoEcho", "videoEchoZoom", "cornerTint"]);
  bindSegmented($("#video-echo-orient"), "videoEchoOrient");
  bindSegmented($("#wave-shape"), "waveShape");
  bindSelect($("#transition-style"), "transitionStyle");
}

function buildParticles() {
  $("#particle-gravity").append(createSliderRow("particleGravity", { bipolar: true }));
  bindSelect($("#particle-count"), "particleCount");
  bindChoice("scene", (index, choices) => {
    $("#particle-section").hidden = choices[index] !== "Particle Fluid";
  });
}

// The Cymatics scene's controls, shown while it's the scene.
let cymaticsShown = false;

function buildCymatics() {
  bindChoice("scene", (index, choices) => {
    cymaticsShown = choices[index] === "Cymatics";
    $("#cymatics-section").hidden = !cymaticsShown;
  });

  bindSegmented($("#cym-mode"), "cymMode");
  bindChoice("cymMode", (index) => { $("#cym-mix-row").hidden = index !== 2; });   // the crossfade is for Blend
  bindSelect($("#cym-symmetry"), "cymSymmetry");
  $("#cym-spin").append(createSliderRow("cymSpin", { bipolar: true }));
  bindSegmented($("#cym-pitch-source"), "cymPitchSource");
  bindChoice("cymPitchSource", (index) => { $("#cym-manual-row").hidden = index !== 2; });
  bindSegmented($("#cym-light-blend"), "cymLightBlend");

  const preset = $("#cym-light-preset");
  preset.replaceChildren(new Option("Choose...", ""), ...info.cymLightPresets.map((name, i) => new Option(name, i)));
  preset.onchange = () => {
    if (preset.value !== "") native.cymLightPreset(Number(preset.value));
    preset.value = "";
  };

  const plane = makeLightPlane($("#cym-plane"), (light) => tabs.children[light].click());

  // One panel per light, one shown at a time.
  const tabs = $("#cym-light-tabs");
  const imageRows = cymImageRows;
  const panels = [];
  for (let l = 1; l <= 4; l++) {
    const id = (setting) => `cymL${l}${setting}`;
    const panel = el("div", "cym-light");
    panel.hidden = l !== 1;

    const onRow = el("div", "row");
    const onSwitch = el("button", "switch", "<span></span>");
    onSwitch.setAttribute("role", "switch");
    onSwitch.title = `Light ${l} on or off`;
    bindShowSwitch(onSwitch, id("On"));
    onRow.append(el("span", "row-label", "On"), onSwitch);

    const shapeRow = el("div", "row");
    const shape = el("select");
    bindSelect(shape, id("Shape"));
    shapeRow.append(el("span", "row-label", "Shape"), shape);

    const centred = new Set([id("X"), id("Y"), id("Rotation")]);
    const sliders = el("div");
    for (const setting of ["Size", "Height", "Softness", "Intensity", "X", "Y", "Aspect", "Rotation", "Detail", "Count", "Rows",
                           "Hue", "Sat", "Kelvin"])
      sliders.append(createSliderRow(id(setting), { bipolar: centred.has(id(setting)) }));

    // Shape-specific settings only where they mean something.
    const rowFor = (setting) => sliders.querySelector(`[data-param="${id(setting)}"]`);
    bindChoice(id("Shape"), (index) => {
      const uses = { Detail: [1, 2, 3, 4, 5, 6], Count: [4, 5, 6], Rows: [4], Aspect: [0, 1, 2, 3, 4, 5, 6] };
      for (const [setting, shapes] of Object.entries(uses)) rowFor(setting).hidden = !shapes.includes(index);
      const name = rowFor("Detail").querySelector(".name > span");
      name.textContent = ["", "Thickness", "Corners", "Thickness", "Bars", "Spikes", "Line Width"][index] || "Thickness";
      rowFor("Count").querySelector(".name > span").textContent = index === 4 ? "Columns" : index === 5 ? "Points" : "Rings";
    });

    // Custom Image: one picture, shared by every light set to it.
    const imageRow = el("div", "row cym-image-row");
    const imageName = el("span", "cym-image-name", "Built-in: LUMEN");
    const imageLoad = el("button", "push small", "Choose...");
    imageLoad.title = "Choose a picture to be this light (bright on dark works best; PNG transparency is kept)";
    imageLoad.onclick = () => native.cymImageChoose();
    const imageClear = el("button", "push small", "&times;");
    imageClear.title = "Back to the built-in picture";
    imageClear.onclick = () => native.cymImageClear().then(applyStatus);
    imageRow.append(el("span", "row-label", "Picture"), imageName, imageLoad, imageClear);
    imageRows.push({ row: imageRow, name: imageName, clear: imageClear });
    bindChoice(id("Shape"), (index) => { imageRow.hidden = index !== 7; });

    const motionRow = el("div", "row");
    const motion = el("select");
    bindSelect(motion, id("Motion"));
    const rate = el("select");
    bindSelect(rate, id("Rate"));
    motionRow.append(el("span", "row-label", "Motion"), motion, rate);
    const motionSliders = el("div");
    motionSliders.append(createSliderRow(id("Travel")), createSliderRow(id("React")));
    bindChoice(id("Motion"), (index) => { rate.hidden = index === 0; motionSliders.firstChild.hidden = index === 0; });

    panel.append(onRow, shapeRow, imageRow, sliders, motionRow, motionSliders);
    panels.push(panel);

    const tab = el("button", "", String(l));
    tab.title = `Light ${l}`;
    tab.onclick = () => {
      panels.forEach((p, i) => { p.hidden = i !== l - 1; });
      [...tabs.children].forEach((t) => t.classList.toggle("selected", t === tab));
      plane.select(l - 1);
    };
    tabs.append(tab);
    // A dot on lights that are on.
    Juce.getSliderState(id("On")).valueChangedEvent.addListener(() => markLights());
  }
  tabs.firstChild.classList.add("selected");
  $("#cym-lights").append(...panels);

  function markLights() {
    [...tabs.children].forEach((tab, i) => tab.classList.toggle("lit", Juce.getSliderState(`cymL${i + 1}On`).getNormalisedValue() > 0.5));
  }
  markLights();
}

// The Cell Culture scene's controls, shown while it's the scene.
function buildCells() {
  bindChoice("scene", (index, choices) => { $("#cells-section").hidden = choices[index] !== "Cell Culture"; });
  bindSelect($("#cell-behaviour"), "cellBehaviour");
  bindSegmented($("#cell-stain"), "cellStain");

  // New Culture is a switch underneath (so it can be MIDI-learned): on while pressed.
  const state = Juce.getSliderState("cellNewCulture");
  const button = $("#cell-new");
  const set = (on) => { state.sliderDragStarted(); state.setNormalisedValue(on ? 1 : 0); state.sliderDragEnded(); };
  button.addEventListener("pointerdown", () => set(true));
  for (const type of ["pointerup", "pointerleave", "pointercancel"])
    button.addEventListener(type, () => { if (state.getNormalisedValue() > 0.5) set(false); });
}

// The Cymatics light panel: the four lights seen from above, over the dish, drawn where they
// are right now (moving and pulsing, from the "cymLights" event), each in its own colour.
// Dragging one sets its position; the dot marks where it's set, which motion and routes move
// the light away from. onPick (light) selects that light's settings below.
function makeLightPlane(canvas, onPick) {
  const span = 1.65;                      // dish radii from the centre to the panel's top edge
  const live = [];                        // per light: { x, y, w, h, rot, on, colour }
  let selected = 0, drag = null, queued = false;

  const id = (l, setting) => `cymL${l + 1}${setting}`;
  const slider = (l, setting) => Juce.getSliderState(id(l, setting));
  const choice = (l, setting) => Juce.getComboBoxState(id(l, setting)).getChoiceIndex();
  const setPos = (l) => ({ x: (slider(l, "X").getNormalisedValue() - 0.5) * 3, y: (slider(l, "Y").getNormalisedValue() - 0.5) * 3 });
  const isOn = (l) => slider(l, "On").getNormalisedValue() > 0.5;

  // Until the first update arrives: the lights as set, unmoved.
  function guess(l) {
    const p = setPos(l);
    const size = 0.03 + Math.pow(slider(l, "Size").getNormalisedValue(), 1.5) * 1.5;
    const stretch = Math.sqrt(Math.max(0.05, slider(l, "Aspect").getScaledValue()));
    return { x: p.x, y: p.y, w: size * stretch, h: size / stretch, rot: slider(l, "Rotation").getScaledValue() * Math.PI / 180,
             on: isOn(l), colour: null };
  }

  let scale = 1, cx = 0, cy = 0;
  const toScreen = (x, y) => [cx + x * scale, cy - y * scale];
  const toPlane = (px, py) => [(px - cx) / scale, (cy - py) / scale];

  // A light's outline in its own unit square (the shader's lightShape), as a path.
  function shapePath(l) {
    const path = new Path2D();
    const shape = choice(l, "Shape");
    const t = Math.min(1, Math.max(0, slider(l, "Detail").getScaledValue()));
    const count = Math.round(slider(l, "Count").getScaledValue());
    const rows = Math.round(slider(l, "Rows").getScaledValue());
    const circle = (r) => { path.moveTo(r, 0); path.arc(0, 0, r, 0, Math.PI * 2); };

    if (shape === 0) circle(1);
    else if (shape === 1) { circle(1); circle(Math.max(0.05, 1 - 0.04 - t * 0.5)); }
    else if (shape === 2) path.roundRect(-1, -1, 2, 2, Math.max(0.001, t));
    else if (shape === 3) { const r = 0.02 + t * 0.3; path.roundRect(-1 - r, -r, 2 + 2 * r, 2 * r, r); }
    else if (shape === 4) {
      path.rect(-1, -1, 2, 2);
      for (let i = 1; i < count; i++) { const x = -1 + 2 * i / count; path.moveTo(x, -1); path.lineTo(x, 1); }
      for (let j = 1; j < rows; j++) { const y = -1 + 2 * j / rows; path.moveTo(-1, y); path.lineTo(1, y); }
    }
    else if (shape === 5) {
      const n = Math.max(3, count);
      const inner = Math.cos(Math.PI / n) * (1 - 0.75 * t);
      for (let k = 0; k < n * 2; k++) {
        const a = Math.PI / 2 + k * Math.PI / n, r = k % 2 ? inner : 1;
        k ? path.lineTo(r * Math.cos(a), r * Math.sin(a)) : path.moveTo(r * Math.cos(a), r * Math.sin(a));
      }
      path.closePath();
    }
    else if (shape === 7) {   // Custom Image: its picture's frame, crossed if there's none
      const a = cymImageAspect || 1;
      const [w, h] = a >= 1 ? [1, 1 / a] : [a, 1];
      path.rect(-w, -h, 2 * w, 2 * h);
      if (!cymImageAspect) { path.moveTo(-w, -h); path.lineTo(w, h); path.moveTo(w, -h); path.lineTo(-w, h); }
    }
    else for (let k = 1; k <= Math.max(1, count); k++) circle(k / Math.max(1, count));
    return path;
  }

  function colourOf(l, light) {
    if (!light.colour) return "rgba(200, 200, 210, 0.9)";
    const [r, g, b] = light.colour, top = Math.max(r, g, b);
    if (top < 0.02) return "rgba(120, 120, 130, 0.8)";   // switched down to nothing
    const c = (v) => Math.round(60 + 195 * Math.min(1, v / top));
    return `rgb(${c(r)}, ${c(g)}, ${c(b)})`;
  }

  function draw() {
    queued = false;
    const ratio = window.devicePixelRatio || 1;
    const width = canvas.clientWidth, height = canvas.clientHeight;
    if (!width || !height) return;
    if (canvas.width !== Math.round(width * ratio) || canvas.height !== Math.round(height * ratio)) {
      canvas.width = Math.round(width * ratio);
      canvas.height = Math.round(height * ratio);
    }
    const ctx = canvas.getContext("2d");
    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    ctx.clearRect(0, 0, width, height);
    scale = height / 2 / span;
    cx = width / 2;
    cy = height / 2;

    // The dish, with a faint grid every half radius
    ctx.lineWidth = 1;
    ctx.strokeStyle = "rgba(255, 255, 255, 0.04)";
    ctx.beginPath();
    for (let g = -3; g <= 3; g++) {
      const [gx] = toScreen(g * 0.5, 0), [, gy] = toScreen(0, g * 0.5);
      ctx.moveTo(gx, 0); ctx.lineTo(gx, height);
      ctx.moveTo(0, gy); ctx.lineTo(width, gy);
    }
    ctx.stroke();
    ctx.beginPath();
    ctx.arc(cx, cy, scale, 0, Math.PI * 2);
    ctx.fillStyle = "rgba(255, 255, 255, 0.025)";
    ctx.fill();
    ctx.strokeStyle = "rgba(255, 255, 255, 0.22)";
    ctx.stroke();

    // The lights: the selected one on top
    const order = [0, 1, 2, 3].filter((l) => l !== selected).concat(selected);
    ctx.font = "600 10px " + getComputedStyle(document.body).getPropertyValue("--font");
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";

    for (const l of order) {
      const light = live[l] ?? guess(l);
      const on = isOn(l), chosen = l === selected;
      const colour = on ? colourOf(l, light) : "rgba(150, 150, 160, 0.5)";
      const [sx, sy] = toScreen(light.x, light.y);
      const matrix = new DOMMatrix([light.w * scale * Math.cos(light.rot), -light.w * scale * Math.sin(light.rot),
                                    -light.h * scale * Math.sin(light.rot), -light.h * scale * Math.cos(light.rot), sx, sy]);
      const outline = new Path2D();
      outline.addPath(shapePath(l), matrix);

      ctx.save();
      ctx.globalAlpha = on ? 1 : 0.6;
      ctx.setLineDash(on ? [] : [3, 3]);
      if (on && chosen) {
        ctx.globalAlpha = 0.18;
        ctx.fillStyle = colour;
        ctx.fill(outline, "evenodd");
        ctx.globalAlpha = 1;
      }
      ctx.lineWidth = chosen ? 1.8 : 1.1;
      ctx.strokeStyle = colour;
      if (on) { ctx.shadowColor = colour; ctx.shadowBlur = chosen ? 8 : 4; }
      ctx.stroke(outline);
      ctx.restore();

      // The handle, where the light is set; a line to it if motion has carried the light off.
      const p = setPos(l);
      const [hx, hy] = toScreen(p.x, p.y);
      if (Math.hypot(hx - sx, hy - sy) > 3) {
        ctx.save();
        ctx.setLineDash([2, 3]);
        ctx.strokeStyle = "rgba(255, 255, 255, 0.25)";
        ctx.beginPath(); ctx.moveTo(hx, hy); ctx.lineTo(sx, sy); ctx.stroke();
        ctx.restore();
      }
      ctx.beginPath();
      ctx.arc(hx, hy, chosen ? 8 : 7, 0, Math.PI * 2);
      ctx.fillStyle = chosen ? colour : "rgba(20, 20, 24, 0.9)";
      ctx.globalAlpha = on ? 1 : 0.6;
      ctx.fill();
      ctx.lineWidth = 1.5;
      ctx.strokeStyle = colour;
      ctx.stroke();
      ctx.fillStyle = chosen ? "#111" : colour;
      ctx.fillText(String(l + 1), hx, hy + 0.5);
      ctx.globalAlpha = 1;
    }
  }

  const redraw = () => { if (!queued) { queued = true; requestAnimationFrame(draw); } };

  // The light under the pointer: a handle first (the selected light's wins), then a shape.
  function pick(px, py) {
    const byHandle = [selected, 0, 1, 2, 3].find((l) => {
      const p = setPos(l), [hx, hy] = toScreen(p.x, p.y);
      return Math.hypot(px - hx, py - hy) < 11;
    });
    if (byHandle !== undefined) return byHandle;
    const ctx = canvas.getContext("2d");
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    for (const l of [selected, 0, 1, 2, 3].filter(isOn)) {
      const light = live[l] ?? guess(l);
      const [sx, sy] = toScreen(light.x, light.y);
      const matrix = new DOMMatrix([light.w * scale * Math.cos(light.rot), -light.w * scale * Math.sin(light.rot),
                                    -light.h * scale * Math.sin(light.rot), -light.h * scale * Math.cos(light.rot), sx, sy]);
      const area = new Path2D();
      area.addPath(shapePath(l), matrix);
      if (ctx.isPointInPath(area, px, py, "nonzero")) return l;
    }
    return undefined;
  }

  const local = (event) => {
    const box = canvas.getBoundingClientRect();
    return [event.clientX - box.left, event.clientY - box.top];
  };

  function moveTo(l, x, y, snap) {
    if (snap) { x = Math.round(x * 10) / 10; y = Math.round(y * 10) / 10; }
    const clamp = (v) => Math.min(1, Math.max(0, v / 3 + 0.5));
    slider(l, "X").setNormalisedValue(clamp(x));
    slider(l, "Y").setNormalisedValue(clamp(y));
    redraw();
  }

  canvas.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    const [px, py] = local(event);
    const l = pick(px, py);
    if (l === undefined) return;
    if (l !== selected) onPick(l);
    const p = setPos(l), [x, y] = toPlane(px, py);
    drag = { light: l, dx: p.x - x, dy: p.y - y, pointer: event.pointerId };
    canvas.setPointerCapture(event.pointerId);
    canvas.classList.add("dragging");
    slider(l, "X").sliderDragStarted();
    slider(l, "Y").sliderDragStarted();
  });
  canvas.addEventListener("pointermove", (event) => {
    if (!drag || event.pointerId !== drag.pointer) return;
    const [x, y] = toPlane(...local(event));
    moveTo(drag.light, x + drag.dx, y + drag.dy, event.shiftKey);
  });
  const endDrag = (event) => {
    if (!drag || event.pointerId !== drag.pointer) return;
    slider(drag.light, "X").sliderDragEnded();
    slider(drag.light, "Y").sliderDragEnded();
    canvas.releasePointerCapture(event.pointerId);
    canvas.classList.remove("dragging");
    drag = null;
  };
  canvas.addEventListener("pointerup", endDrag);
  canvas.addEventListener("pointercancel", endDrag);
  canvas.addEventListener("dblclick", (event) => {
    const l = pick(...local(event));
    if (l === undefined) return;
    slider(l, "X").sliderDragStarted(); slider(l, "Y").sliderDragStarted();
    moveTo(l, 0, 0, false);
    slider(l, "X").sliderDragEnded(); slider(l, "Y").sliderDragEnded();
  });

  // Redraw when any light's setting changes, and with each live update.
  for (let l = 0; l < 4; l++) {
    for (const setting of ["On", "X", "Y", "Size", "Aspect", "Rotation", "Detail", "Count", "Rows"])
      slider(l, setting).valueChangedEvent.addListener(redraw);
    Juce.getComboBoxState(id(l, "Shape")).valueChangedEvent.addListener(redraw);
  }
  backend.addEventListener("cymLights", (values) => {
    for (let l = 0; l < 4; l++) {
      const v = values.slice(l * 9, l * 9 + 9);
      if (v.length < 9) return;
      live[l] = { x: v[0], y: v[1], w: v[2], h: v[3], rot: v[4], on: v[5] > 0.5, colour: [v[6], v[7], v[8]] };
    }
    redraw();
  });
  new ResizeObserver(redraw).observe(canvas);
  redraw();

  return { select(l) { selected = l; redraw(); } };
}

function applyCymaticsStatus(cym) {
  if (!cym || !cymaticsShown) return;
  cymImageAspect = cym.imageAspect || 0;
  for (const { name, clear } of cymImageRows) {
    name.textContent = cym.imageMissing ? `Missing: ${cym.imageMissing}` : cym.imageError || cym.image || "Built-in: LUMEN";
    name.title = cym.imageMissing ? missingText : name.textContent;
    clear.hidden = !cym.image && !cym.imageMissing;
  }
  $("#cym-pitch").textContent = `${cym.hz.toFixed(cym.hz < 100 ? 1 : 0)} Hz (${cym.note})` + (cym.sure ? "" : ", held");
  $("#cym-pitch-dot").className = "dot " + (cym.sure || cym.held ? "ok" : "");
}

function buildModulators() {
  buildLfos();
  buildSteps();
  bindSelect($("#env-trigger"), "envTrigger");

  for (const card of $$(".modulator")) {
    const scope = $(".mod-scope", card);
    if (scope) makeScope(scope, card.dataset.source);
    buildModRoutes($(".mod-routes", card), card.dataset.source);
  }
}

// ---------------------------------------------------------------------------
// Meters, status, OSC

// Shows modulation on the sliders it moves (any row for that setting: tab, search, cards).
// Which rows are on screen is read for all of them first, then the bands are moved, so the
// page lays itself out once per update rather than once per slider; unchanged bands are left alone.
function applyModulation(values) {
  const visible = [];
  info.modulatedIds.forEach((id, i) => {
    const rows = sliderRows.get(id);
    if (!rows) return;
    for (const row of rows) {
      if (row.modulation && row.offsetParent !== null) visible.push([row, i]);
    }
  });

  for (const [row, i] of visible) {
    const m = row.modulation;
    const set = Math.min(1, Math.max(0, m.state.getNormalisedValue()));
    const live = Math.min(1, Math.max(0, values[i] ?? set));
    const active = Math.abs(live - set) > 0.004;

    if (active !== m.shown) {
      m.shown = active;
      row.classList.toggle("modulated", active);
    }
    if (!active) continue;
    if (Math.abs(live - (m.lastLive ?? -1)) < 0.001 && Math.abs(set - (m.lastSet ?? -1)) < 0.001) continue;

    m.lastLive = live;
    m.lastSet = set;
    m.band.style.left = `${Math.min(set, live) * 100}%`;
    m.band.style.width = `${Math.abs(live - set) * 100}%`;
    m.band.classList.toggle("down", live < set);   // brightest toward the live value
    m.dot.style.left = `${live * 100}%`;
  }
}

// Eleven meters share the footer, so their labels are short; the full name is the tooltip.
const meterLabels = { Level: "Lvl", Onset: "Hit", Brightness: "Brt", Snare: "Snr" };

function buildMeters() {
  const footer = $("#meters");
  // The audio cues, then the drums (whose levels sit further along the meters event).
  const shown = [...info.sources.slice(1, info.numAudioSources).map((name, i) => [name, i]),
                 ...info.sources.slice(info.firstDrumSource, info.firstDrumSource + 3).map((name, i) => [name, info.firstDrumSource - 1 + i])];
  const levels = [];
  shown.forEach(([name, index], n) => {
    const meter = el("div", "meter" + (n === info.numAudioSources - 1 ? " first-drum" : ""));
    const bar = el("div", "bar");
    const level = el("div", "level");
    bar.append(level);
    meter.append(bar, el("div", "label", meterLabels[name] ?? name.replace(" Ramp", "")));
    meter.title = name;
    footer.append(meter);
    levels[index] = level;
  });

  backend.addEventListener("meters", (values) => {
    values.forEach((v, i) => { if (levels[i]) levels[i].style.height = `${Math.round(v * 100)}%`; });
    drawScopes(values);
  });
}

function applyStatus(status) {
  const port = $("#osc-port");
  if (document.activeElement !== port) port.value = status.oscPort;

  $("#osc-dot").className = "dot " + (status.oscConnected ? "ok" : "error");
  $("#osc-status").textContent = status.oscConnected ? "Listening" : "Port unavailable";
  $("#osc-last").textContent = status.lastOsc || "None yet";
  $("#popout-button").classList.toggle("on", status.popOut);
  $("#sidechain-dot").className = "dot " + (status.sidechain ? "ok" : "");
  $("#sidechain-status").textContent = status.sidechain ? "Connected: the SC cues follow it" : "Not connected";
  if (status.media) applyMediaStatus(status.media);
  applyCymaticsStatus(status.cymatics);
  if (status.layerB) applyLayerBStatus(status.layerB);
  if (status.presets) applyLibraryStatus(status);
  if (status.syphon) applySyphonStatus(status.syphon);
  if (status.record) applyRecordStatus(status.record);
  if (status.cues) applyCueStatus(status.cues);
  if (status.render) applyRenderStatus(status.render, status.popOut);
  if (status.decks) applyDeckStatus(status);
  if (status.mapping) {
    $("#map-enabled").classList.toggle("on", status.mapping.enabled);
    $("#map-enabled").setAttribute("aria-checked", String(status.mapping.enabled));
    $("#map-edit").classList.toggle("on", status.mapping.editing);
    $("#map-edit").textContent = status.mapping.editing ? "Done" : "Edit corners";
    $("#map-curved").classList.toggle("on", status.mapping.curved);
    $("#map-curved").setAttribute("aria-checked", String(status.mapping.curved));
    $("#map-points").textContent = status.mapping.points ? `${status.mapping.points} edge point${status.mapping.points === 1 ? "" : "s"}` : "";
    renderMapSurfaces(status.mapping);
  }
  $("#limit-flashing").classList.toggle("on", !!status.limitFlashing);
  $("#limit-flashing").setAttribute("aria-checked", String(!!status.limitFlashing));
  if (status.overlay) applyOverlayStatus(status.overlay, status.previewPaused);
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
// Search: find any control by name, on any tab, and use it right in the results.

const choiceIds = new Set(window.__JUCE__.initialisationData.__juce__comboBoxes ?? []);

function groupOf(id) {
  if (/^perf|^blackout|^strobeRate|^crossfade|^launch|^macro/.test(id)) return "Perform";
  if (/^cym/.test(id)) return "Cymatics";
  if (/^cell/.test(id)) return "Cell Culture";
  if (/^shader/.test(id)) return "Shaders";
  if (/^mod\d/.test(id)) return "Routes";
  if (/^(lfo|step|env)/.test(id)) return "Modulators";
  if (/^fx\d/.test(id) || id.startsWith("media") || id.startsWith("model") || id.startsWith("layerB")) return "Media";
  if (["inputGain", "attack", "release", "onsetSensitivity", "fallbackBpm", "analyseBus"].includes(id)) return "Audio";
  if (id.startsWith("cycle") || id === "transition") return "Auto Cycle";
  if (id.startsWith("clip")) return "Library";
  return "Visuals";
}

const searchIndex = info.params.filter((p) => !/^lfo\dBipolar$/.test(p.id)).map((p) => {
  // Numbered controls (layers, routes) need their full name to make sense out of context.
  const label = /^(fx|mod|lfo)\d|^model|^steps|^env|^particle|^layerB|^cym/.test(p.id) ? p.name : nameOf(p.id);
  return { id: p.id, label, group: groupOf(p.id), text: `${label} ${p.name} ${groupOf(p.id)}`.toLowerCase() };
});
const resultRows = new Map();   // built on first match, then reused

function resultRowFor(entry) {
  if (resultRows.has(entry.id)) return resultRows.get(entry.id);

  let row;
  if (choiceIds.has(entry.id)) {
    row = el("div", "row");
    const select = el("select");
    row.append(el("span", "row-label", entry.label), select);
    (/^fx\dType$/.test(entry.id) ? bindEffectSelect : bindSelect)(select, entry.id);
  } else {
    row = createSliderRow(entry.id, { label: entry.label, bipolar: /^mod\d+Amt$|Depth$/.test(entry.id) });
  }

  resultRows.set(entry.id, row);
  return row;
}

let lastTab = "visuals";

function showPage(name) {
  $$(".page").forEach((page) => page.classList.toggle("selected", page.dataset.page === name));
  $("#pages").scrollTop = 0;
}

function runSearch(query) {
  const terms = query.toLowerCase().split(/\s+/).filter(Boolean);
  document.body.classList.toggle("searching", terms.length > 0);

  if (terms.length === 0) {
    showPage(lastTab);
    return;
  }

  const matches = searchIndex.filter((entry) => terms.every((term) => entry.text.includes(term))).slice(0, 40);
  const results = $("#search-results");
  results.replaceChildren();

  let group = "";
  for (const entry of matches) {
    if (entry.group !== group) {
      group = entry.group;
      results.append(el("div", "result-group", group));
    }
    results.append(resultRowFor(entry));
  }

  $("#search-count").textContent = matches.length;
  $("[data-page=search]").classList.toggle("no-results", matches.length === 0);
  if (!$("[data-page=search]").classList.contains("selected")) showPage("search");
}

function buildSearch() {
  const input = $("#search");
  $("#search-icon").innerHTML = icons.search;
  input.addEventListener("input", () => runSearch(input.value));
  input.addEventListener("keydown", (event) => {
    if (event.key === "Escape") {
      input.value = "";
      runSearch("");
      input.blur();
    }
  });
}

// Small counts next to section labels, like "SHAPE 6".
function addSectionCounts() {
  for (const heading of $$("h2")) {
    if (heading.querySelector(".count")) continue;
    const card = heading.nextElementSibling;
    if (!card?.classList.contains("card")) continue;

    // Count routes or layers if the card holds them, otherwise sliders, but only for
    // cards that are just a list of sliders (a count of mixed controls means little).
    const groups = $$(".route, .layer", card).length;
    const mixed = card.querySelector(".segmented, .dropzone, select, button:not(.slider-row button)");
    const count = groups || (mixed ? 0 : $$(".slider-row", card).length);
    if (count > 0) heading.append(el("span", "count", String(count)));
  }
}

// ---------------------------------------------------------------------------
// Collapsible sections: click a heading to fold its section away; Option/Alt-click folds or
// unfolds every section on the tab. Remembered between sessions (where the web view allows).

const collapsedKey = "lumen.collapsedSections";
let collapsedSections = new Set();
try { collapsedSections = new Set(JSON.parse(localStorage.getItem(collapsedKey) ?? "[]")); } catch { /* not available */ }

function saveCollapsed() {
  try { localStorage.setItem(collapsedKey, JSON.stringify([...collapsedSections])); } catch { /* not available */ }
}

const sectionHeadings = [];   // { heading, body, key, page }

function setCollapsed(entry, collapsed) {
  entry.heading.classList.toggle("collapsed", collapsed);
  entry.body.classList.toggle("collapsed", collapsed);
  entry.heading.setAttribute("aria-expanded", String(!collapsed));
  collapsed ? collapsedSections.add(entry.key) : collapsedSections.delete(entry.key);
}

// Wraps everything after each heading (up to the next one) in a section body.
function makeCollapsible(container, page) {
  let body = null;

  for (const child of [...container.children]) {
    if (child.tagName === "H2") {
      const title = [...child.childNodes].filter((n) => n.nodeType === Node.TEXT_NODE).map((n) => n.textContent).join("").trim();
      body = el("div", "section-body");
      child.after(body);
      child.classList.add("collapsible");
      child.setAttribute("role", "button");
      child.title = "Click to fold this section away (Option-click: all sections on this tab)";
      child.append(el("span", "chevron", icons.right));

      const entry = { heading: child, body, key: `${page}:${title}`, page };
      sectionHeadings.push(entry);
      setCollapsed(entry, collapsedSections.has(entry.key));

      child.addEventListener("click", (event) => {
        const collapse = !child.classList.contains("collapsed");
        const targets = event.altKey ? sectionHeadings.filter((e) => e.page === page) : [entry];
        targets.forEach((e) => setCollapsed(e, collapse));
        saveCollapsed();
      });
    } else if (child.querySelector(":scope > h2")) {
      // A group that's shown or hidden as a whole (e.g. the 3D model or particle controls)
      // has its own sections.
      body = null;
      makeCollapsible(child, page);
    } else if (body !== null) {
      body.append(child);
    }
  }
}

function buildCollapsibleSections() {
  for (const page of $$(".page")) {
    if (page.dataset.page !== "search") makeCollapsible(page, page.dataset.page);
  }
}

// ---------------------------------------------------------------------------
// Keyboard: the same shortcuts as the visuals window

document.addEventListener("keydown", (event) => {
  if (event.target.closest("input, select, textarea") || event.metaKey || event.ctrlKey) return;

  const actions = {
    " ": () => native.stepChoice("scene", 1),
    ArrowRight: () => native.stepChoice("scene", 1),
    ArrowLeft: () => native.stepChoice("scene", -1),
    ArrowUp: () => native.stepChoice("palette", 1),
    ArrowDown: () => native.stepChoice("palette", -1),
    p: () => native.stepChoice("palette", 1),
    r: () => native.randomise(),
    Escape: () => learning && setLearning(false),
    "/": () => $("#search").focus(),
  };
  // 1-9 and 0: jump straight to the first ten scenes
  for (let k = 0; k <= 9; ++k)
    actions[String(k)] = () => Juce.getComboBoxState("scene").setChoiceIndex(k === 0 ? 9 : k - 1);

  const action = actions[event.key.length === 1 ? event.key.toLowerCase() : event.key];
  if (action) {
    event.preventDefault();
    action();
  }
});

// ---------------------------------------------------------------------------

function init() {
  $("#logo-mark").innerHTML = icons.logo;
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
      lastTab = tab.dataset.page;
      $("#search").value = "";
      document.body.classList.remove("searching");
      showPage(lastTab);
    };
  });

  $$("[data-sliders]").forEach((card) => {
    for (const id of card.dataset.sliders.split(" ")) card.append(createSliderRow(id));
  });

  buildSceneDeck();
  bindSelect($("#cycle-length"), "cycleLength");
  bindSegmented($("#cycle-mode"), "cycleMode", cycleLabels);
  bindSegmented($("#analyse-bus"), "analyseBus");
  buildSceneGrid();
  buildPalettes();
  buildRoutes();
  buildModulators();
  buildParticles();
  buildCymatics();
  buildCells();
  buildMilkdropControls();
  buildMedia();
  buildShaderSlots();
  buildLibrary();
  buildSyphon();
  buildRecording();
  buildDisplay();
  buildPerform();
  buildSidebarZoom();
  buildGamepad();
  buildOverlays();
  buildCues();
  buildMeters();
  buildOscAddresses();
  buildSearch();
  addSectionCounts();
  buildCollapsibleSections();
  $("#palette-count").textContent = info.palettes.length;

  $("#random-button").onclick = () => native.randomise();
  $("#popout-button").onclick = () => native.togglePopOut();
  $("#learn-button").onclick = () => setLearning(!learning);
  $("#learn-start").onclick = () => setLearning(!learning);
  $("#learn-done").onclick = () => setLearning(false);

  backend.addEventListener("learn", applyLearnState);
  backend.addEventListener("modulation", applyModulation);
  backend.addEventListener("status", applyStatus);
  backend.addEventListener("shaders", applyShaderState);
  native.requestState().then((state) => {
    applyLearnState(state.learn);
    applyStatus(state.status);
    applyPadState(state.gamepad);
    applyMacroState(state.macros);
    shaderLibraryList = state.shaderLibrary ?? [];
    applyShaderState(state.shaders);
    applySidebarZoom(state.sidebarZoom ?? 100);
  });

  // The first time Lumen opens, a short tour of where things are.
  $("#tour-start").onclick = () => startTour();
  // Before it, once on each computer, the warning about flashing lights.
  const tourIfNew = () => native.tourSeen().then((seen) => { if (!seen) startTour(); });
  native.flashingAsked().then((asked) => { if (asked) tourIfNew(); else askAboutFlashing(tourIfNew); });

  // No browser context menu ("Reload" etc.) inside a plugin.
  document.addEventListener("contextmenu", (event) => event.preventDefault());
}

// ---------------------------------------------------------------------------
// Tour: a few cards, each on a tab, pointing at what's there. Shown once, the first time
// Lumen opens; again from Control > Sidebar > Take the tour.

const tourSteps = [
  { page: null, title: "Welcome to Lumen",
    text: "Lumen turns the sound coming into it into visuals. This quick tour shows where everything is. It takes a minute, and you can leave it any time." },
  { page: "visuals", title: "Visuals",
    text: "Pick a <b>scene</b> (the pattern) and a <b>palette</b> (the colours). The sliders below shape it. Everything already moves with the music." },
  { page: "library", title: "Library",
    text: "<b>Presets</b> are complete looks: click one to switch. New here? Try the starters at the end of the list, like <b>Glass Tunnel</b> and <b>Spectrum Halo</b>. <b>Clips</b> are your own pictures and videos, to step through." },
  { page: "perform", title: "Perform",
    text: "For playing live: <b>Blackout</b>, the <b>Pads</b> (Strobe, Flash...), eight <b>Macro</b> knobs that each move several settings, and <b>Launch</b>, which makes changes wait for the next beat and fade in." },
  { page: "media", title: "Media",
    text: "Drop a photo, video or 3D model onto the visuals, or choose your <b>camera</b> (an iPhone nearby works too). <b>Layer B</b> mixes in a second one. <b>Effect Layers</b> add glitch, glow and more." },
  { page: "shaders", title: "Shaders",
    text: "Extra effects and pictures, made by others or by you (ISF files). <b>Quality: Auto</b> keeps things smooth on any Mac." },
  { page: "modulation", title: "Routes",
    text: "A route connects a sound (the bass, the kick, a sidechained track's <b>SC</b> cues...) to a setting, so it moves when that sound plays. A few are set up already." },
  { page: "output", title: "Output",
    text: "Open the <b>stage window</b> for a projector or second screen (the square button at the top, or double-click the visuals). Add your name or lyrics as <b>Text</b>, map onto surfaces, or <b>Record</b> a video." },
  { page: null, title: "That's it",
    text: "To find any control, type in the <b>search</b> box at the top. MIDI Learn (the knob button) puts any slider on your controller. You can take this tour again from <b>Control</b> &rsaquo; Sidebar." },
];
let tourIndex = -1;

function askAboutFlashing(done) {
  const card = el("div", "tour-card");
  card.id = "flashing-card";
  card.setAttribute("role", "alertdialog");
  card.setAttribute("aria-labelledby", "flashing-title");
  card.innerHTML = `<h3 id="flashing-title">Flashing lights</h3>
    <p>Lumen can flash and strobe quickly, which can trigger seizures in people with <b>photosensitive epilepsy</b>.
    <b>Limit flashing</b> keeps its own flashes under three a second. Clips, custom shaders and fast scenes can still flash.
    You can change this on the <b>Perform</b> tab.</p>
    <div class="tour-buttons"><button class="push small" id="flashing-allow">Don't limit</button><span></span>
    <button class="push small primary" id="flashing-limit">Limit flashing</button></div>`;
  document.body.append(card);
  const answer = (limit) => native.setLimitFlashing(limit).then((status) => { applyStatus(status); card.remove(); done(); });
  $("#flashing-allow").onclick = () => answer(false);
  $("#flashing-limit").onclick = () => answer(true);
  $("#flashing-limit").focus();
}

function startTour() {
  tourIndex = 0;
  if (!$("#tour")) {
    const card = el("div", "tour-card");
    card.id = "tour";
    card.innerHTML = `<div class="tour-step" id="tour-step"></div><h3 id="tour-title"></h3><p id="tour-text"></p>
      <div class="tour-buttons"><button class="push small" id="tour-skip">Skip</button><span></span>
      <button class="push small" id="tour-back">Back</button><button class="push small primary" id="tour-next">Next</button></div>`;
    document.body.append(card);
    $("#tour-skip").onclick = endTour;
    $("#tour-back").onclick = () => showTourStep(tourIndex - 1);
    $("#tour-next").onclick = () => (tourIndex >= tourSteps.length - 1 ? endTour() : showTourStep(tourIndex + 1));
  }
  $("#tour").hidden = false;
  showTourStep(0);
}

function showTourStep(index) {
  tourIndex = Math.max(0, Math.min(tourSteps.length - 1, index));
  const step = tourSteps[tourIndex];
  $("#tour-step").textContent = `${tourIndex + 1} / ${tourSteps.length}`;
  $("#tour-title").textContent = step.title;
  $("#tour-text").innerHTML = step.text;
  $("#tour-back").disabled = tourIndex === 0;
  $("#tour-next").textContent = tourIndex === tourSteps.length - 1 ? "Done" : "Next";
  $$("#tabs button").forEach((tab) => tab.classList.toggle("tour-target", tab.dataset.page === step.page));
  if (step.page) $(`#tabs [data-page=${step.page}]`).click();
}

function endTour() {
  $("#tour").hidden = true;
  $$("#tabs button").forEach((tab) => tab.classList.remove("tour-target"));
  tourIndex = -1;
  native.tourDone();
}

init();
