export function makeRng(seedInit) {
  let s = seedInit >>> 0;
  return {
    next() {
      s = (s * 1664525 + 1013904223) >>> 0;
      return s / 4294967296;
    },
    range(a, b) {
      return a + (b - a) * this.next();
    },
  };
}

export function squareContext(size) {
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  return canvas.getContext('2d');
}

export function pngBase64(ctx) {
  return ctx.canvas.toDataURL('image/png').split(',')[1];
}
