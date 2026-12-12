import { useMemo } from "react";
import { createApiClient } from "./api/client";
import { createStore } from "./storage/createStore";
import { InputPage } from "./pages/InputPage";
import { LessonPage } from "./pages/LessonPage";
import { PodcastPage } from "./pages/PodcastPage";
import { PodcastStudioPage } from "./pages/PodcastStudioPage";
import { lessonHash, podcastHash, studioHash, useRoute } from "./router";
import "./styles.css";

export function App() {
  const route = useRoute();
  const api = useMemo(() => createApiClient(), []);
  const store = useMemo(() => createStore(), []);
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
        <nav aria-label="Main">
          <a href="#">Lesson</a>
          <a href={studioHash}>Podcast studio</a>
        </nav>
      </header>
      <main id="main" tabIndex={-1}>
        {route.page === "podcasts" ? (
          <PodcastStudioPage
            api={api}
            onCreated={(id) => {
              window.location.hash = podcastHash(id);
            }}
          />
        ) : route.page === "podcast" ? (
          <PodcastPage key={route.id} api={api} podcastId={route.id} onGone={() => (window.location.hash = studioHash)} />
        ) : route.page === "lesson" ? (
          // key: a different lesson id starts from a clean state
          <LessonPage key={route.id} api={api} store={store} lessonId={route.id} onNew={goNew} />
        ) : (
          <InputPage
            api={api}
            store={store}
            onCreated={(id) => {
              window.location.hash = lessonHash(id);
            }}
          />
        )}
      </main>
    </>
  );
}
