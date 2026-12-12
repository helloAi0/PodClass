#include "services/library_service.hpp"

#include <algorithm>

namespace podclass::services {

LibraryService::LibraryService(std::shared_ptr<storage::ILessonRepository> lessons,
                               std::shared_ptr<storage::ITutorRepository> tutor,
                               std::shared_ptr<storage::IPodcastRepository> podcasts,
                               std::shared_ptr<storage::IAudioUsage> usage, std::shared_ptr<storage::AudioStore> audio)
    : lessons_(std::move(lessons)),
      tutor_(std::move(tutor)),
      podcasts_(std::move(podcasts)),
      usage_(std::move(usage)),
      audio_(std::move(audio)) {}

Result<DeleteReport> LibraryService::collect_garbage(std::vector<std::string> hashes) {
    hashes.erase(std::remove_if(hashes.begin(), hashes.end(), [](const std::string& h) { return h.empty(); }),
                 hashes.end());
    std::sort(hashes.begin(), hashes.end());
    hashes.erase(std::unique(hashes.begin(), hashes.end()), hashes.end());
    DeleteReport report;
    for (const auto& hash : hashes) {
        auto used = usage_->audio_in_use(hash);
        if (!used) return used.error();
        if (*used) {
            ++report.files_kept;
            continue;
        }
        auto removed = audio_->remove(hash, ".wav");
        if (!removed) return removed.error();
        if (*removed) ++report.files_removed;
    }
    return report;
}

Result<DeleteReport> LibraryService::delete_lesson(const std::string& id) {
    const std::lock_guard lock(mutex_);
    auto record = lessons_->get(id);
    if (!record) return record.error();
    if (record->status == storage::LessonStatus::Generating) {
        return Error{ErrorCode::Conflict, "the lesson is still being made; cancel it first"};
    }
    auto turns = tutor_->turns(id);
    if (!turns) return turns.error();
    std::vector<std::string> hashes;
    for (const auto& s : record->segments) hashes.push_back(s.audio_hash);
    for (const auto& t : *turns) {
        if (t.status == storage::TurnStatus::Pending) {
            return Error{ErrorCode::Conflict, "an answer is still being prepared; try again in a moment"};
        }
        hashes.push_back(t.audio_hash);
    }
    if (auto removed = lessons_->remove(id); !removed) return removed.error();
    return collect_garbage(std::move(hashes));
}

Result<DeleteReport> LibraryService::delete_podcast(const std::string& id) {
    const std::lock_guard lock(mutex_);
    auto record = podcasts_->get_podcast(id);
    if (!record) return record.error();
    if (record->status == storage::PodcastStatus::Generating) {
        return Error{ErrorCode::Conflict, "the podcast is still being written; cancel it first"};
    }
    if (record->render == storage::RenderStatus::Rendering) {
        return Error{ErrorCode::Conflict, "the podcast is being voiced; cancel that first"};
    }
    std::vector<std::string> hashes;
    for (const auto& a : record->audio) hashes.push_back(a.hash);
    hashes.push_back(record->episode_hash);
    if (auto removed = podcasts_->remove_podcast(id); !removed) return removed.error();
    return collect_garbage(std::move(hashes));
}

}  // namespace podclass::services
