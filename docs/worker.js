// Runs the C code away from the page, so the page never freezes.
// Each message is { id, name, values }: call engine[name](...values).

importScripts('image_tool.js', 'engine.js');
const ready = createEngine();

onmessage = async ({ data: { id, name, values } }) => {
  try {
    const engine = await ready;
    const answer = engine[name](...values);
    // Hand large byte arrays over instead of copying them.
    postMessage({ id, answer }, answer instanceof Uint8Array ? [answer.buffer] : []);
  } catch (error) {
    postMessage({ id, error: error.message || String(error) });
  }
};
