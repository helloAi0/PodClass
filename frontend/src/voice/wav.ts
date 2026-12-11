/** Speech goes to the server as the one WAV shape it accepts: 16 kHz, mono, 16-bit PCM (API_SPECIFICATION.md, STT). */
export const SPEECH_RATE = 16000;

/** Joins the recorded chunks and converts to 16 kHz by averaging the input samples that fall into each output sample. */
export function resampleTo16k(chunks: ReadonlyArray<Float32Array>, inputRate: number): Float32Array {
  let total = 0;
  for (const c of chunks) total += c.length;
  const ratio = inputRate / SPEECH_RATE;
  const outLength = Math.floor(total / ratio);
  const out = new Float32Array(outLength);
  // Walk the chunks once, without first copying them into one big array.
  let chunkIndex = 0;
  let offset = 0; // index of the first sample of chunks[chunkIndex] within the whole recording
  const sampleAt = (i: number): number => {
    while (chunkIndex < chunks.length && i >= offset + chunks[chunkIndex]!.length) {
      offset += chunks[chunkIndex]!.length;
      chunkIndex += 1;
    }
    return chunks[chunkIndex]?.[i - offset] ?? 0;
  };
  for (let o = 0; o < outLength; o += 1) {
    const start = Math.floor(o * ratio);
    const end = Math.max(start + 1, Math.min(total, Math.floor((o + 1) * ratio)));
    let sum = 0;
    for (let i = start; i < end; i += 1) sum += sampleAt(i);
    out[o] = sum / (end - start);
  }
  return out;
}

export function peak(samples: Float32Array): number {
  let p = 0;
  for (const s of samples) p = Math.max(p, Math.abs(s));
  return p;
}

export function encodeWav16k(samples: Float32Array): Blob {
  const bytes = new ArrayBuffer(44 + samples.length * 2);
  const v = new DataView(bytes);
  const text = (at: number, s: string) => {
    for (let i = 0; i < s.length; i += 1) v.setUint8(at + i, s.charCodeAt(i));
  };
  text(0, "RIFF");
  v.setUint32(4, 36 + samples.length * 2, true);
  text(8, "WAVE");
  text(12, "fmt ");
  v.setUint32(16, 16, true);
  v.setUint16(20, 1, true); // PCM
  v.setUint16(22, 1, true); // mono
  v.setUint32(24, SPEECH_RATE, true);
  v.setUint32(28, SPEECH_RATE * 2, true);
  v.setUint16(32, 2, true);
  v.setUint16(34, 16, true);
  text(36, "data");
  v.setUint32(40, samples.length * 2, true);
  samples.forEach((s, i) => {
    const clamped = Math.max(-1, Math.min(1, Number.isFinite(s) ? s : 0));
    v.setInt16(44 + i * 2, Math.round(clamped * (clamped < 0 ? 32768 : 32767)), true);
  });
  return new Blob([bytes], { type: "audio/wav" });
}
