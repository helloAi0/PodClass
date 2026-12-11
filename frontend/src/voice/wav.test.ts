import { describe, expect, it } from "vitest";
import { encodeWav16k, peak, resampleTo16k } from "./wav";

async function bytesOf(blob: Blob): Promise<DataView> {
  return new DataView(await blob.arrayBuffer());
}

describe("encodeWav16k", () => {
  it("writes the exact header the server expects", async () => {
    const view = await bytesOf(encodeWav16k(new Float32Array([0, 0.5, -0.5, 1, -1])));
    const text = (at: number, n: number) => String.fromCharCode(...Array.from({ length: n }, (_, i) => view.getUint8(at + i)));
    expect(text(0, 4)).toBe("RIFF");
    expect(text(8, 4)).toBe("WAVE");
    expect(view.getUint16(20, true)).toBe(1); // PCM
    expect(view.getUint16(22, true)).toBe(1); // mono
    expect(view.getUint32(24, true)).toBe(16000);
    expect(view.getUint16(34, true)).toBe(16);
    expect(view.getUint32(40, true)).toBe(10);
    expect(view.byteLength).toBe(44 + 10);
    expect(view.getUint32(4, true)).toBe(view.byteLength - 8);
    expect(view.getInt16(46, true)).toBe(16384);
    expect(view.getInt16(50, true)).toBe(32767);
    expect(view.getInt16(52, true)).toBe(-32768);
  });

  it("clamps and silences values that are not valid samples", async () => {
    const view = await bytesOf(encodeWav16k(new Float32Array([5, -5, Number.NaN])));
    expect([view.getInt16(44, true), view.getInt16(46, true), view.getInt16(48, true)]).toEqual([32767, -32768, 0]);
  });

  it("is labelled audio/wav", () => {
    expect(encodeWav16k(new Float32Array(3)).type).toBe("audio/wav");
  });
});

describe("resampleTo16k", () => {
  it("keeps 16 kHz audio as it is, across chunk boundaries", () => {
    const out = resampleTo16k([new Float32Array([1, 2, 3]), new Float32Array([4, 5])], 16000);
    expect(Array.from(out)).toEqual([1, 2, 3, 4, 5]);
  });

  it("turns 48 kHz into a third as many samples by averaging", () => {
    const out = resampleTo16k([new Float32Array([0, 3, 6]), new Float32Array([9, 12, 15])], 48000);
    expect(Array.from(out)).toEqual([3, 12]);
  });

  it("handles 44.1 kHz without drifting: one second in is one second out", () => {
    const out = resampleTo16k([new Float32Array(44100).fill(0.25)], 44100);
    expect(out.length).toBe(16000);
    expect(out[0]).toBeCloseTo(0.25, 6);
    expect(out[15999]).toBeCloseTo(0.25, 6);
  });

  it("returns nothing for nothing", () => {
    expect(resampleTo16k([], 48000).length).toBe(0);
  });
});

describe("peak", () => {
  it("is the loudest sample", () => {
    expect(peak(new Float32Array([0.1, -0.7, 0.3]))).toBeCloseTo(0.7);
    expect(peak(new Float32Array(0))).toBe(0);
  });
});
