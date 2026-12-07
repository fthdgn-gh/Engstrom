#include "android_picked_folder.h"

#include "android_files.h"
#include "core/log.h"
#include "core/storage.h"

#include <SDL3/SDL.h>
#include <jni.h>
#include <unistd.h>

#include <cstdlib>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace platform::android_picked {

namespace {

namespace storage = core::storage;

// ---- The activity's side (EngstromActivity.java) ----

JNIEnv* jni() {
    return static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
}

// The activity's class, kept: a thread of the game's own cannot look it up
// by name (its class loader is the system's).
jclass activityClass() {
    static jclass cls = [] {
        JNIEnv* env = jni();
        jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
        jclass local = env->GetObjectClass(activity);
        jclass global = static_cast<jclass>(env->NewGlobalRef(local));
        env->DeleteLocalRef(local);
        env->DeleteLocalRef(activity);
        return global;
    }();
    return cls;
}

bool failed(JNIEnv* env) {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    return true;
}

std::string text(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(s, chars);
    return out;
}

int callInt(const char* name) {
    JNIEnv* env = jni();
    const jmethodID m = env->GetStaticMethodID(activityClass(), name, "()I");
    const int value = env->CallStaticIntMethod(activityClass(), m);
    return failed(env) ? 0 : value;
}

bool canRead(const std::string& uri) {
    JNIEnv* env = jni();
    const jmethodID m = env->GetStaticMethodID(activityClass(), "canRead", "(Ljava/lang/String;)Z");
    jstring u = env->NewStringUTF(uri.c_str());
    const bool ok = env->CallStaticBooleanMethod(activityClass(), m, u);
    env->DeleteLocalRef(u);
    return !failed(env) && ok;
}

int openDocument(const std::string& uri, const std::string& id) {
    JNIEnv* env = jni();
    const jmethodID m =
        env->GetStaticMethodID(activityClass(), "openDocument", "(Ljava/lang/String;Ljava/lang/String;)I");
    jstring u = env->NewStringUTF(uri.c_str());
    jstring d = env->NewStringUTF(id.c_str());
    const int fd = env->CallStaticIntMethod(activityClass(), m, u, d);
    env->DeleteLocalRef(u);
    env->DeleteLocalRef(d);
    return failed(env) ? -1 : fd;
}

// ---- The folder's files ----

struct Fd {
    int fd = -1;
    ~Fd() {
        if (fd >= 0) close(fd);
    }
};

class FdFile final : public storage::File {
public:
    FdFile(std::shared_ptr<Fd> fd, uint64_t size) : fd_(std::move(fd)), size_(size) {}
    uint64_t size() const override { return size_; }
    bool readAt(uint64_t offset, void* out, size_t size) override {
        if (offset + size > size_) return false;
        auto* to = static_cast<char*>(out);
        while (size > 0) {
            const ssize_t n = pread(fd_->fd, to, size, off_t(offset));
            if (n <= 0) return false;
            to += n, offset += uint64_t(n), size -= size_t(n);
        }
        return true;
    }

private:
    std::shared_ptr<Fd> fd_;  // (pread: no shared position, any thread)
    uint64_t size_;
};

class PickedTree final : public storage::Tree {
public:
    // `lines`: EngstromActivity.listTree's.
    PickedTree(std::string uri, const std::vector<std::string>& lines) : uri_(std::move(uri)) {
        for (const std::string& line : lines) {
            const size_t a = line.find('\t'), b = line.find('\t', a + 1), c = line.find('\t', b + 1);
            if (a == std::string::npos || b == std::string::npos || c == std::string::npos) continue;
            Entry e;
            e.folder = line[0] == 'D';
            e.size = std::strtoull(line.c_str() + a + 1, nullptr, 10);
            e.id = line.substr(b + 1, c - b - 1);
            const std::string path = line.substr(c + 1);
            const size_t slash = path.rfind('/');
            children_[slash == std::string::npos ? std::string() : path.substr(0, slash)].push_back(
                slash == std::string::npos ? path : path.substr(slash + 1));
            entries_[path] = std::move(e);
        }
    }

    size_t size() const { return entries_.size(); }

    storage::Kind kind(const std::string& relative) const override {
        if (relative.empty()) return storage::Kind::Folder;
        const auto it = entries_.find(relative);
        if (it == entries_.end()) return storage::Kind::None;
        return it->second.folder ? storage::Kind::Folder : storage::Kind::File;
    }

    std::unique_ptr<storage::File> open(const std::string& relative) const override {
        const auto it = entries_.find(relative);
        if (it == entries_.end() || it->second.folder) return nullptr;
        std::shared_ptr<Fd> fd = opened(relative, it->second.id);
        if (!fd) return nullptr;
        return std::make_unique<FdFile>(std::move(fd), it->second.size);
    }

    std::vector<std::string> list(const std::string& relative) const override {
        const auto it = children_.find(relative);
        return it == children_.end() ? std::vector<std::string>() : it->second;
    }

private:
    struct Entry {
        bool folder = false;
        uint64_t size = 0;
        std::string id;  // the document's, the provider's own
    };

    // A file's descriptor, kept for the next read (the archives are read an
    // entry at a time, and each open asks Android: slow); the least recently
    // used closed past kKept.
    std::shared_ptr<Fd> opened(const std::string& path, const std::string& id) const {
        static constexpr size_t kKept = 32;
        {
            const std::lock_guard<std::mutex> guard(lock_);
            for (auto it = kept_.begin(); it != kept_.end(); ++it) {
                if (it->first != path) continue;
                kept_.splice(kept_.begin(), kept_, it);
                return kept_.front().second;
            }
        }
        auto fd = std::make_shared<Fd>();
        fd->fd = openDocument(uri_, id);
        if (fd->fd < 0) return nullptr;
        const std::lock_guard<std::mutex> guard(lock_);
        kept_.emplace_front(path, fd);
        if (kept_.size() > kKept) kept_.pop_back();
        return fd;
    }

    std::string uri_;
    std::unordered_map<std::string, Entry> entries_;
    std::unordered_map<std::string, std::vector<std::string>> children_;
    mutable std::mutex lock_;
    mutable std::list<std::pair<std::string, std::shared_ptr<Fd>>> kept_;
};

// Lists the folder at `uri` and serves it at kRoot; false when it cannot be read.
bool serve(const std::string& uri) {
    const Uint64 start = SDL_GetTicks();
    JNIEnv* env = jni();
    const jmethodID m = env->GetStaticMethodID(activityClass(), "listTree", "(Ljava/lang/String;)[Ljava/lang/String;");
    jstring u = env->NewStringUTF(uri.c_str());
    auto array = static_cast<jobjectArray>(env->CallStaticObjectMethod(activityClass(), m, u));
    env->DeleteLocalRef(u);
    if (failed(env) || !array) return false;
    std::vector<std::string> lines;
    const jsize n = env->GetArrayLength(array);
    lines.reserve(size_t(n));
    for (jsize i = 0; i < n; ++i) {
        auto s = static_cast<jstring>(env->GetObjectArrayElement(array, i));
        lines.push_back(text(env, s));
        env->DeleteLocalRef(s);
    }
    env->DeleteLocalRef(array);
    auto tree = std::make_shared<PickedTree>(uri, lines);
    core::logInfo("android: the chosen folder " + uri + ": " + std::to_string(tree->size()) + " files and folders, " +
                  std::to_string(SDL_GetTicks() - start) + " ms to list");
    storage::mount(kRoot, std::move(tree));
    return true;
}

// The chosen folder's path once listed and served (listed once a run, and
// again when another is chosen).
std::string served;

// Where the chosen folder's address is kept.
std::string keptAt() {
    const std::string user = android_files::userFolder();
    return user.empty() ? std::string() : user + "picked-folder.txt";
}

} // namespace

std::string folder(bool& readable) {
    readable = true;
    if (!served.empty()) return served;
    const std::string kept = keptAt();
    size_t size = 0;
    void* data = kept.empty() ? nullptr : SDL_LoadFile(kept.c_str(), &size);
    if (!data) return {};
    std::string uri(static_cast<const char*>(data), size);
    SDL_free(data);
    while (!uri.empty() && (uri.back() == '\n' || uri.back() == '\r')) uri.pop_back();
    if (uri.empty()) return {};
    if (!canRead(uri) || !serve(uri)) {
        core::logWarning("android: the chosen folder " + uri + " can no longer be read");
        readable = false;
        return std::string(kRoot) + "/";
    }
    served = std::string(kRoot) + "/";
    return served;
}

void pick() {
    JNIEnv* env = jni();
    const jmethodID m = env->GetStaticMethodID(activityClass(), "pickFolder", "()Z");
    env->CallStaticBooleanMethod(activityClass(), m);
    failed(env);
}

int pickState() {
    const int state = callInt("pickState");
    if (state != 1) return state;
    JNIEnv* env = jni();
    const jmethodID m = env->GetStaticMethodID(activityClass(), "pickedUri", "()Ljava/lang/String;");
    auto s = static_cast<jstring>(env->CallStaticObjectMethod(activityClass(), m));
    const std::string uri = failed(env) ? std::string() : text(env, s);
    if (s) env->DeleteLocalRef(s);
    if (uri.empty()) return 2;
    const std::string kept = keptAt();
    if (kept.empty() || !SDL_SaveFile(kept.c_str(), uri.data(), uri.size())) {
        core::logError("android: cannot keep the chosen folder in " + kept + ": " + SDL_GetError());
    }
    core::logInfo("android: folder chosen: " + uri);
    served.clear();  // listed again by the next folder()
    return 1;
}

} // namespace platform::android_picked
