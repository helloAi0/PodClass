# Phase 7, Task 1 — Image Validation and Metadata Stripping

1. **Concept.** A photo upload is untrusted bytes. Decide what it is from the bytes, check it is well-formed and not absurdly large, and remove everything not needed to draw it (GPS, camera, text, trailing data).
2. **Architecture.** Pure function `sanitize_image(bytes, limits) -> Result<CleanImage>` in `services/`; no I/O. Task 2 puts it behind an HTTP endpoint and a store.
3. **Workflow.** size check → magic bytes (JPEG `FF D8 FF`, PNG 8-byte signature) → walk segments/chunks (every length checked against the file) → read dimensions → limits → copy only allowed parts → stop at the image end.
4. **Technology.** Plain C++20, no image library: the formats' segment/chunk structure is simple and a hand-written walker is easy to test.
5. **Files.** `src/services/image_sanitizer.{hpp,cpp}`, `tests/unit/image_sanitizer_test.cpp`.
6. **Code.** JPEG: keep JFIF (APP0), Adobe (APP14), tables, frame, scan; drop APP1–APP13/15 and comments. PNG: keep IHDR, PLTE, tRNS, IDAT, IEND; verify CRC-32.
7. **Key ideas.** Pixel bomb: a small file can claim 60000×60000 pixels, so dimensions are limited before anything decodes it. Trailing bytes after the end marker are a classic hiding place. Orientation is read before the EXIF is removed because a phone photo without it can look sideways. A bug found by a test: a later XMP block reset the orientation to 1; only the first EXIF block counts.
8. **Run.** `cmake --build build --target podclass_unit_tests && ./podclass_unit_tests --gtest_filter='ImageSanitizer*'`
9. **Expected.** 10 tests pass.
10. **Debug.** "not a JPEG or PNG" for a phone photo → likely HEIC; set the phone to "most compatible" or convert. "cut off" → incomplete upload.
11. **Test.** Truncating a file at every third byte must always fail cleanly (run under ASan to prove no over-read).
12. **Next.** Task 2: store the cleaned bytes under a random name and add `POST /api/v1/images`.
13. **GitHub.** "Phase 7 Task 1: image sanitiser".
