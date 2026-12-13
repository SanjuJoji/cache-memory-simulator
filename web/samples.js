/* Sample memory access sequences. Addresses are decimal numbers. */
window.SAMPLE_SEQUENCES = [
  {
    id: "sequential",
    name: "Sequential walk",
    description: "Bytes 0 to 252, four bytes apart: every access is a new block.",
    addresses: [0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60,
                64, 68, 72, 76, 80, 84, 88, 92, 96, 100, 104, 108, 112, 116, 120, 124],
  },
  {
    id: "conflict",
    name: "Conflict loop",
    description: "Two addresses that map to the same set, read again and again.",
    addresses: [0, 64, 0, 64, 0, 64, 0, 64, 0, 64],
  },
  {
    id: "working-set",
    name: "Working set",
    description: "A small hot loop that fits in a 256-byte cache.",
    addresses: [0, 16, 32, 48, 0, 16, 32, 48, 0, 16, 32, 48, 0, 16, 32, 48],
  },
  {
    id: "stride",
    name: "Strided access",
    description: "Stride of 32 bytes through 1 KiB: block 0, 2, 4 and so on.",
    addresses: [0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416,
                448, 480, 512, 544, 576, 608],
  },
  {
    id: "matrix",
    name: "Matrix row loop",
    description: "A 4x4 byte matrix walked by rows, then by columns.",
    addresses: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15],
  },
  {
    id: "mixed",
    name: "Mixed traffic",
    description: "A few hot blocks with occasional far jumps.",
    addresses: [16, 20, 32, 4096, 16, 20, 32, 4096, 8480, 16, 20, 32],
  },
];
