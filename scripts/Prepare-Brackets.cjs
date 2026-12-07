// Decode the stock BC3 bracket mask and expand its stroke without resizing it.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

// The stock Texture2D uses BC3, with one 16-byte block per 4 x 4 texels.
const blockSize = 16;
const blockWidth = 4;

/** Read the largest inline cooked mip and validate its storage layout. */
function readMip(data) {
    const format = data.indexOf("PF_DXT5");
    assert.ok(format >= 0, "The source texture is not BC3.");
    // UE 4.27 stores dimensions immediately after this inline bulk payload.
    const start = format + 40;
    const length = data.readUInt32LE(start - 12);
    const end = start + length;
    const width = data.readUInt32LE(end);
    const height = data.readUInt32LE(end + 4);
    assert.deepEqual([width, height, length], [128, 512, 65536], "Unexpected stock mip layout.");
    return { width, height, blocks: data.subarray(start, end) };
}

/** Decode a BC3 alpha block using its eight-entry interpolation table. */
function alphaTable(first, last) {
    if (first > last) {
        return [first, last, ...Array.from({ length: 6 }, (_, i) => Math.floor(((6 - i) * first + (i + 1) * last) / 7))];
    }
    return [first, last, ...Array.from({ length: 4 }, (_, i) => Math.floor(((4 - i) * first + (i + 1) * last) / 5)), 0, 255];
}

/** Decode the original mask, retaining the edges of the white bracket. */
function decode({ width, height, blocks }) {
    const out = new Uint8Array(width * height);
    for (let y = 0; y < height; y += blockWidth) {
        for (let x = 0; x < width; x += blockWidth) {
            const block = (y * width / blockWidth / blockWidth + x / blockWidth) * blockSize;
            const alphas = alphaTable(blocks[block], blocks[block + 1]);
            const ids = blocks.readUIntLE(block + 2, 6);
            for (let texel = 0; texel < 16; texel++) {
                const index = Math.floor(ids / 8 ** texel) % 8;
                out[(y + Math.floor(texel / 4)) * width + x + texel % 4] = alphas[index];
            }
        }
    }
    return out;
}

/** Expand both sides of the stroke by the same distance. */
function dilate(input, width, height, radius) {
    const expanded = new Uint8Array(input.length);
    const offsets = [];
    const limit = Math.ceil(radius);
    for (let dy = -limit; dy <= limit; dy++) {
        for (let dx = -limit; dx <= limit; dx++) {
            const weight = Math.min(1, Math.max(0, radius + 1 - Math.hypot(dx, dy)));
            if (weight) offsets.push({ dx, dy, weight });
        }
    }
    for (let y = 0; y < height; y++) {
        for (let x = 0; x < width; x++) {
            let alpha = 0;
            for (const { dx, dy, weight } of offsets) {
                const sx = x + dx;
                const sy = y + dy;
                if (sx >= 0 && sx < width && sy >= 0 && sy < height) {
                    alpha = Math.max(alpha, input[sy * width + sx] * weight);
                }
            }
            expanded[y * width + x] = Math.round(alpha);
        }
    }
    return expanded;
}

/** Write a top-to-bottom BGRA TGA that Unreal imports as a UI texture. */
function writeTga(file, alpha, width, height) {
    const bytes = Buffer.alloc(18 + alpha.length * 4, 255);
    bytes.fill(0, 0, 18);
    bytes[2] = 2;
    bytes.writeUInt16LE(width, 12);
    bytes.writeUInt16LE(height, 14);
    bytes[16] = 32;
    bytes[17] = 0x28;
    alpha.forEach((value, index) => { bytes[18 + index * 4 + 3] = value; });
    fs.writeFileSync(file, bytes);
}

/** Measure the half-opacity stroke width on the straight central segment. */
function strokeWidth(alpha, width, height) {
    return alpha.subarray(width * (height / 2), width * (height / 2 + 1)).filter((value) => value >= 128).length;
}

const [, , source, out] = process.argv;
const mip = readMip(fs.readFileSync(source));
const stock = decode(mip);
const originalWidth = strokeWidth(stock, mip.width, mip.height);
assert.ok(originalWidth > 2, "The original mask was not decoded.");
writeTga(path.join(out, "Stock.tga"), stock, mip.width, mip.height);

// Target 1.5× on the main waves and a slightly heavier peak wave.
for (const [name, weight] of [["T_SAI_Band", 1.5], ["T_SAI_Peak", 1.7]]) {
    const expanded = dilate(stock, mip.width, mip.height, originalWidth * (weight - 1) / 2);
    const measured = strokeWidth(expanded, mip.width, mip.height);
    assert.ok(Math.abs(measured / originalWidth - weight) <= .15, "Stroke growth outside tolerance.");
    writeTga(path.join(out, name + ".tga"), expanded, mip.width, mip.height);
    console.log(name + ": " + originalWidth + " -> " + measured + " texels");
}
