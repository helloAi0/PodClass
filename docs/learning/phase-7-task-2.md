# Phase 7, Task 2 — Photo Upload Endpoint and Store

1. **Concept.** Accept a photo safely: the server names the file, stores only sanitised bytes, and lets the client delete it when done.
2. **Architecture.** `image_routes` → `sanitize_image` (Task 1) → `ImageStore` (disk). The gateway learns a per-route body limit.
3. **Workflow.** POST raw bytes → sanitise → check declared type equals real type → capacity check → write temp file → rename → 201 with metadata.
4. **Technology.** Raw binary body instead of multipart: no multipart parser to attack, and the browser sends a `Blob` with `fetch`.
5. **Files.** `src/api/image_routes.*`, `src/storage/image_store.*`, `Route::max_body_bytes` in `router.hpp`, `ApiGateway::transport_body_limit`, `util::new_image_id`, tests `image_routes_test.cpp`, `fakes/sample_image.hpp`.
6. **Code.** See files; `main.cpp` registers the routes under `<data>/images`.
7. **Key ideas.** Two body limits: the transport must let 8 MiB through, then each route enforces its own (1 MiB default). Ids are validated before any path is built, so `../` cannot reach the disk. Capacity caps stop one client filling the disk.
8. **Run.** `curl -X POST -H "Content-Type: image/jpeg" --data-binary @photo.jpg http://127.0.0.1:8080/api/v1/images`
9. **Expected.** `201` with an `img_…` id; the stored file has no GPS text.
10. **Debug.** 415 → wrong `Content-Type`; 400 "does not match" → a PNG sent as `image/jpeg`; 429 → delete old photos.
11. **Test.** `./podclass_unit_tests --gtest_filter='ImageRoutes*'`
12. **Next.** Task 3: `IOCREngine` and Gemini vision turn a stored photo into text blocks with confidence flags.
13. **GitHub.** "Phase 7 Task 2: photo upload endpoint".
