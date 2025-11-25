Module.compile = (buffer, opts) => {
  const fs = require('node:fs');
  const res = {};

  let bufferp = _malloc(buffer.length);
  let binarypp = 0;
  let sizep = 0;
  let textpp = 0;

  opts = {
    binary: true,
    text: false,
    ...opts
  };

  HEAPU8.set(buffer, bufferp);

  if (opts.binary) {
    binarypp = _malloc(4);
    sizep = _malloc(4);
  }

  if (opts.text) {
    textpp = _malloc(4);
  }

  if (!Module._VM_Compile(bufferp, binarypp, sizep, textpp)) {
    return null;
  }

  if (opts.binary) {
    const binaryp = HEAPU32[binarypp >> 2];
    const size = HEAPU32[sizep >> 2];

    res.binary = HEAPU8.slice(binaryp, binaryp + size);

    _free(binarypp);
    _free(sizep);
  }

  if (opts.text) {
    const textp = HEAPU32[textpp >> 2];

    res.text = UTF8ToString(textp);

    _free(textp);
    _free(textpp);
  }

  return res;
};
