import { useMemo } from "react";
import { createApiClient } from "./api/client";
import { InputPage } from "./pages/InputPage";
import { LessonPage } from "./pages/LessonPage";
import { lessonHash, useRoute } from "./router";
import "./styles.css";

export function App() {
  const route = useRoute();
  const api = useMemo(() => createApiClient(), []);
  const goNew = () => {
    window.location.hash = "";
  };

  return (
    <>
      <a className="skip-link" href="#main">
        Skip to content
      </a>
      <header className="site-header">
        <a href="#" className="brand" aria-label="PodClass home">
          PodClass
        </a>
      </header>
      <main id="main" tabIndex={-1}>
        {route.page === "lesson" ? (
          // key: a different lesson id starts from a clean state
          <LessonPage key={route.id} api={api} lessonId={route.id} onNew={goNew} />
        ) : (
          <InputPage
            api={api}
            onCreated={(id) => {
              window.location.hash = lessonHash(id);
            }}
          />
        )}
      </main>
    </>
  );
}
