const app = document.querySelector("esp-app");
const style = document.createElement("style");
style.textContent = `
  :root { color-scheme: light dark; font: 16px system-ui,sans-serif }
  body { margin: 0; background: Canvas; color: CanvasText }
  esp-app { display: block; max-width: 42rem; margin: auto; padding: 1rem }
  h1 { margin: .25rem 0 1rem; font-size: 1.55rem }
  details { border: 1px solid GrayText; border-radius: .55rem; margin: .65rem 0 }
  summary { padding: .8rem; cursor: pointer; font-weight: 650 }
  label { display: flex; gap: .7rem; align-items: center; justify-content: space-between;
    padding: .65rem .8rem; border-top: 1px solid color-mix(in srgb, CanvasText 15%, transparent) }
  input, select, button { font: inherit; max-width: 55% }
  input[type=number] { width: 6rem }
  form { display: flex; flex-wrap: wrap; gap: .6rem; padding: .8rem }
  output { overflow-wrap: anywhere; text-align: right }
  p { margin: .6rem 0 }
`;
document.head.append(style);

function add(tag, parent, text) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  parent.append(node);
  return node;
}

add("h1", app, "Radar 360");
const status = add("p", app, "Connecting…");
status.setAttribute("role", "status");
const settings = add("div", app);
const groups = new Map();
const entities = new Map();

function section(name, weight = 100) {
  if (groups.has(name)) return groups.get(name).node;
  const node = add("details", settings);
  node.open = name === "Map layers";
  add("summary", node, name);
  const after = [...groups.values()].find(group => group.weight > weight);
  if (after) settings.insertBefore(node, after.node);
  groups.set(name, {node, weight});
  return node;
}

async function post(path, body) {
  try {
    const response = await fetch(path, {method: "POST", body});
    if (!response.ok) throw new Error(await response.text());
    return true;
  } catch (error) {
    status.textContent = `Request failed. ${error.message}`;
    return false;
  }
}

function makeControl(row, entity) {
  const domain = entity.domain;
  const path = "/" + domain + "/" + encodeURIComponent(entity.id.slice(domain.length + 1));
  const send = (action, args) => post(path + "/" + action + (args ? "?" + new URLSearchParams(args) : ""), "");
  if (domain === "switch" || domain === "light") {
    const input = add("input", row);
    input.type = "checkbox";
    input.onchange = async () => {
      if (!await send(input.checked ? "turn_on" : "turn_off")) input.checked = !input.checked;
    };
    if (domain === "switch") return data => { input.checked = data.value === true || data.state === "ON"; };
    const brightness = add("input", row);
    Object.assign(brightness, {type: "range", min: 1, max: 255});
    brightness.setAttribute("aria-label", entity.name + " brightness");
    brightness.onchange = () => send("turn_on", {brightness: brightness.value});
    return data => {
      input.checked = data.state === "ON";
      if (data.brightness != null && document.activeElement !== brightness) brightness.value = data.brightness;
    };
  }
  if (domain === "button") {
    add("button", row, "Run").onclick = () => send("press");
    return () => {};
  }
  if (domain === "select") {
    const input = add("select", row);
    for (const option of entity.option || []) add("option", input, option);
    input.onchange = () => send("set", {option: input.value});
    return data => { input.value = data.value; };
  }
  if (domain === "text" || domain === "number") {
    const input = add("input", row);
    input.type = domain;
    if (domain === "number") Object.assign(input, {
      min: entity.min_value, max: entity.max_value, step: entity.step,
    });
    input.onchange = () => {
      if (input.reportValidity()) send("set", {value: input.value});
    };
    return data => { if (document.activeElement !== input) input.value = data.value ?? ""; };
  }
  const output = add("output", row);
  return data => { output.textContent = data.state ?? data.value ?? ""; };
}

const update = add("details", app);
add("summary", update, "Firmware update");
const form = add("form", update);
const file = add("input", form);
Object.assign(file, {type: "file", name: "update", accept: ".bin", required: true});
file.setAttribute("aria-label", "OTA firmware file");
const upload = add("button", form, "Upload firmware");
form.onsubmit = async event => {
  event.preventDefault();
  upload.disabled = true;
  status.textContent = "Uploading firmware…";
  if (await post("/update", new FormData(form))) status.textContent = "Firmware uploaded. Radar restarting…";
  upload.disabled = false;
};

const stream = new EventSource("/events");
stream.addEventListener("ping", event => {
  status.textContent = "Connected";
  const info = JSON.parse(event.data);
  update.hidden = !info.ota;
});
stream.onerror = () => { status.textContent = "Reconnecting…"; };
stream.addEventListener("sorting_group", event => {
  const group = JSON.parse(event.data);
  section(group.name, group.sorting_weight);
});
stream.addEventListener("state", event => {
  const data = JSON.parse(event.data);
  if (!entities.has(data.id)) {
    if (!data.domain || !data.name || data.is_disabled_by_default) return;
    const name = data.sorting_group || (data.entity_category === 1 ? "Setup" : "Status");
    const parent = section(name);
    const row = add("label", parent);
    row.dataset.weight = data.sorting_weight ?? 50;
    const after = [...parent.querySelectorAll("label")].find(other => +other.dataset.weight > +row.dataset.weight);
    if (after) parent.insertBefore(row, after);
    add("span", row, data.name);
    entities.set(data.id, {data: {}, render: makeControl(row, data)});
  }
  const entity = entities.get(data.id);
  Object.assign(entity.data, data);
  entity.render(entity.data);
});
