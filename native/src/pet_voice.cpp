#include "pet_voice.h"

#include <QString>
#include <atomic>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>

namespace hexagon {
namespace {
using Microsoft::WRL::ComPtr;

ComPtr<ISpVoice> chineseVoice() {
    ComPtr<ISpObjectTokenCategory> voices;
    if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(voices.GetAddressOf()))) ||
        FAILED(voices->SetId(SPCAT_VOICES, FALSE)))
        return {};

    ComPtr<ISpVoice> voice;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(voice.GetAddressOf()))))
        return {};

    // Desktop SAPI stores language IDs in hexadecimal. Prefer Mandarin (mainland, Singapore, Taiwan).
    for (const auto *language : {L"Language=804", L"Language=1004", L"Language=404", L"Language=C04",
                                 L"Language=1404"}) {
        ComPtr<IEnumSpObjectTokens> tokens;
        if (FAILED(voices->EnumTokens(language, nullptr, tokens.GetAddressOf())))
            continue;
        ComPtr<ISpObjectToken> token;
        while (tokens->Next(1, token.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
            if (SUCCEEDED(voice->SetVoice(token.Get())))
                return voice;
        }
    }
    return {};
}
} // namespace

struct PetVoice::State {
    std::mutex mutex;
    std::wstring pending;
    unsigned long long revision = 0;
    bool running = false;
    bool muted = false;
    std::atomic<bool> speaking = false;

    // Called with mutex held. Invalidate both queued speech and any phrase already playing.
    void cancel() {
        ++revision;
        pending.clear();
        speaking = false;
    }

    void playPending(ISpVoice *voice) {
        for (;;) {
            std::wstring phrase;
            unsigned long long playingRevision;
            {
                std::lock_guard lock(mutex);
                speaking = false;
                phrase.swap(pending);
                if (phrase.empty() || !voice) {
                    running = false;
                    return;
                }
                playingRevision = revision;
            }
            if (FAILED(voice->Speak(phrase.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML,
                                    nullptr)))
                continue;
            while (voice->WaitUntilDone(30) == S_FALSE) {
                {
                    std::lock_guard lock(mutex);
                    if (revision == playingRevision) {
                        speaking = true;
                        continue;
                    }
                }
                voice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
                break;
            }
        }
    }

    void run() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            playPending(nullptr);
            return;
        }
        {
            const auto voice = chineseVoice();
            playPending(voice.Get());
        }
        CoUninitialize();
    }
};

PetVoice::PetVoice() : state(std::make_shared<State>()) {}
PetVoice::~PetVoice() {
    stop();
}

void PetVoice::speak(const QString &text) {
    std::lock_guard lock(state->mutex);
    if (state->muted || text.isEmpty())
        return;
    state->pending = text.toStdWString();
    ++state->revision;
    if (!state->running) {
        // Hold only shared request state in the worker so stopping or destroying the UI never waits on COM.
        try {
            std::thread([shared = state] { shared->run(); }).detach();
            state->running = true;
        } catch (const std::system_error &) {
            state->cancel();
        }
    }
}

void PetVoice::stop() {
    std::lock_guard lock(state->mutex);
    state->cancel();
}

void PetVoice::setMuted(bool muted) {
    std::lock_guard lock(state->mutex);
    state->muted = muted;
    if (muted)
        state->cancel();
}

bool PetVoice::isSpeaking() const {
    return state->speaking.load();
}

} // namespace hexagon
