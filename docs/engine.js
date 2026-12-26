// Calls the C code. Used by worker.js, by page.js when a worker cannot start,
// and by the tests in Node. image_tool.js must be loaded first.

async function createEngine(options) {
  const tool = await createImageTool(options);
  const call = (name, returns, types = [], values = []) =>
    tool.ccall(name, returns, types, values);

  // The C code explains what went wrong, so its message goes to the person.
  const stop = () => { throw new Error(call('api_error', 'string')); };

  const filters = [];
  for (let i = 0; i < call('api_filter_count', 'number'); i++) {
    const get = (what, type) => call(`api_filter_${what}`, type, ['number'], [i]);
    filters.push({
      name: get('name', 'string'),
      min: get('min', 'number'),
      max: get('max', 'number'),
      start: get('start', 'number'),
    });
  }

  return {
    filters: () => filters,

    // bytes: the whole file as a Uint8Array.
    open(bytes) {
      tool.FS.writeFile('/in', bytes);
      const failed = call('api_open', 'number', ['string'], ['/in']) !== 0;
      tool.FS.unlink('/in');
      if (failed) stop();
      return {
        width: call('api_width', 'number'),
        height: call('api_height', 'number'),
        transparent: call('api_channels', 'number') === 4,
        format: call('api_format', 'string'),
      };
    },

    // Returns the milliseconds the filter took, measured inside the C code.
    run(name, amount) {
      const ms = call('api_run', 'number', ['string', 'number'], [name, amount]);
      if (ms < 0) stop();
      return ms;
    },

    // A small copy for the screen, as RGBA bytes.
    preview(which, width, height) {
      const at = call('api_preview', 'number', ['number', 'number', 'number'],
        [which === 'after' ? 1 : 0, width, height]);
      if (!at) throw new Error('There is not enough memory to show this picture.');
      return tool.HEAPU8.slice(at, at + width * height * 4);
    },

    // What a filter would give, shrunk, as RGBA bytes. Leaves the result alone.
    thumbnail(name, amount, width, height) {
      const at = call('api_thumbnail', 'number', ['string', 'number', 'number', 'number'],
        [name, amount, width, height]);
      if (!at) throw new Error('There is not enough memory to show this picture.');
      return tool.HEAPU8.slice(at, at + width * height * 4);
    },

    reset: () => call('api_reset', null),

    // extension: '.png', '.jpg' or '.bmp'. Returns the bytes of the file.
    save(extension) {
      const path = '/out' + extension;
      try {
        if (call('api_save', 'number', ['string'], [path]) !== 0) stop();
        return tool.FS.readFile(path);
      } finally {
        if (tool.FS.analyzePath(path).exists) tool.FS.unlink(path);
      }
    },

    // The 44 numbers described above api_explain in web/wasm_api.c.
    explain(x, y, radius) {
      const at = call('api_explain', 'number', ['number', 'number', 'number'],
        [x, y, radius]) / 4;
      return Array.from(tool.HEAPU32.subarray(at, at + 44));
    },

    // The 25 pixels the loupe shows, as RGBA bytes.
    around(x, y) {
      const at = call('api_around', 'number', ['number', 'number'], [x, y]);
      return tool.HEAPU8.slice(at, at + 100);
    },

    memoryBytes: () => tool.HEAPU8.length,
  };
}

if (typeof module !== 'undefined') module.exports = { createEngine };
