#include "MpvController.h"
#include <clocale>
#include <iostream>
#include <algorithm>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QStandardPaths>
#include <QDateTime>
#include <QSettings>
#include <QCursor>
#include <QProcess>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QGuiApplication>
#include <QScreen>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

MpvController::MpvController(intptr_t wid, QObject *parent)
    : QObject(parent), m_wid(wid), m_eqBands(10, 0.0)
{
    initMpv(wid);

    m_eventTimer = new QTimer(this);
    m_eventTimer->setInterval(20);
    connect(m_eventTimer, &QTimer::timeout, this, &MpvController::processMpvEvents);
    m_eventTimer->start();
}

MpvController::~MpvController() {
    shutdown();
}

void MpvController::shutdown() {
    if (m_eventTimer) {
        m_eventTimer->stop();
    }
    if (!m_mpv) {
        return;
    }
    if (m_isRecording) {
        const QString outTarget = m_recordOutput;
        const QString tempFile = m_recordTempFile;
        const QString fmt = m_recordFormat;
        const QString recordedFile = (fmt == "mkv") ? outTarget : tempFile;
        mpv_set_property_string(m_mpv, "stream-record", "");
        m_isRecording = false;
        emit recordingStateChanged(false);

        qint64 lastSize = -1;
        for (int i = 0; i < 20; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            const qint64 sz = QFile::exists(recordedFile) ? QFileInfo(recordedFile).size() : 0;
            if (sz > 0 && sz == lastSize) break;
            lastSize = sz;
        }
        finalizeRecording(outTarget, tempFile, fmt, false);
    }

    mpv_handle *handle = m_mpv;
    m_mpv = nullptr;

    // Persist watch-later position asynchronously before tearing down the handle,
    // then pause so the video output stops queuing new frames during teardown.
    if (m_resumeEnabled && !m_currentFile.isEmpty() && !m_finishEmitted) {
        const char *wlCmd[] = {"write-watch-later-config", nullptr};
        mpv_command_async(handle, 0, wlCmd);
    }
    int pauseFlag = 1;
    mpv_set_property_async(handle, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);

    // Run mpv_terminate_destroy with a bounded wait so a Mesa DRI3/X11 Present
    // deadlock (xcb_wait_for_special_event) cannot leave a zombie process alive
    // pinning GPU VRAM/GTT and ZRAM in the background.
    auto state = std::make_shared<std::pair<std::mutex, std::condition_variable>>();
    auto done = std::make_shared<bool>(false);

    std::thread destroyThread([handle, state, done]() {
        mpv_terminate_destroy(handle);
        std::lock_guard<std::mutex> lock(state->first);
        *done = true;
        state->second.notify_all();
    });

    bool finished = false;
    {
        std::unique_lock<std::mutex> lock(state->first);
        finished = state->second.wait_for(lock, std::chrono::milliseconds(2000), [&done]() { return *done; });
    }

    if (finished) {
        destroyThread.join();
        m_shutdownTimedOut = false;
    } else {
        destroyThread.detach();
        m_shutdownTimedOut = true;
    }
}

void MpvController::setPropertyString(const char *name, const QString &value) {
    if (m_mpv) {
        mpv_set_property_string(m_mpv, name, value.toUtf8().constData());
    }
}

void MpvController::initMpv(intptr_t wid) {
    std::setlocale(LC_NUMERIC, "C");

    m_mpv = mpv_create();
    if (!m_mpv) {
        std::cerr << "Failed to create mpv instance." << std::endl;
        return;
    }

    if (wid != 0) {
        int64_t w = static_cast<int64_t>(wid);
        mpv_set_option(m_mpv, "wid", MPV_FORMAT_INT64, &w);
    }

    mpv_set_option_string(m_mpv, "keep-open", "yes");
    mpv_set_option_string(m_mpv, "idle", "yes");
    // Do not keep a GPU VO/swapchain open when idle or stopped (frees 100% of VRAM/GTT)
    mpv_set_option_string(m_mpv, "force-window", "no");
    mpv_set_option_string(m_mpv, "auto-window-resize", "no");
    mpv_set_option_string(m_mpv, "keepaspect-window", "no");
    mpv_set_option_string(m_mpv, "input-default-bindings", "no");
    mpv_set_option_string(m_mpv, "input-vo-keyboard", "no");
    mpv_set_option_string(m_mpv, "input-cursor", "no");
    mpv_set_option_string(m_mpv, "cursor-autohide", "no");
    mpv_set_option_string(m_mpv, "cursor-autohide-fs-only", "no");
    mpv_set_option_string(m_mpv, "osc", "no");
    mpv_set_option_string(m_mpv, "osd-level", "1");
    mpv_set_option_string(m_mpv, "vo", "gpu,xv,x11");
    mpv_set_option_string(m_mpv, "hwdec", "auto-safe");
    // Keep GPU FBOs, scaler LUTs, VAAPI surface pool, and demuxer caches bounded for low-VRAM iGPUs
    mpv_set_option_string(m_mpv, "fbo-format", "rgb10_a2");
    mpv_set_option_string(m_mpv, "cscale", "bilinear");
    mpv_set_option_string(m_mpv, "dscale", "bilinear");
    mpv_set_option_string(m_mpv, "hdr-compute-peak", "no");
    mpv_set_option_string(m_mpv, "hwdec-extra-frames", "2");
    mpv_set_option_string(m_mpv, "demuxer-max-bytes", "48MiB");
    mpv_set_option_string(m_mpv, "demuxer-max-back-bytes", "16MiB");
    mpv_set_option_string(m_mpv, "ao", "pipewire,pulse,alsa");
    mpv_set_option_string(m_mpv, "ytdl", "yes");
    mpv_set_option_string(m_mpv, "load-scripts", "yes");
    mpv_set_option_string(m_mpv, "volume-max", "200");
    mpv_set_option_string(m_mpv, "user-agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36 PetPlayer");
    mpv_set_option_string(m_mpv, "demuxer-lavf-o", "reconnect=1,reconnect_streamed=1,reconnect_delay_max=5");
    mpv_set_option_string(m_mpv, "hls-bitrate", "max");
    mpv_set_option_string(m_mpv, "network-timeout", "10");
    QSettings s("PetPlayerLinux", "PetPlayer");
    m_resumeEnabled = s.value("general/resume", true).toBool();
    if (m_resumeEnabled) {
        mpv_set_option_string(m_mpv, "save-position-on-quit", "yes");
        mpv_set_option_string(m_mpv, "resume-playback", "yes");
        mpv_set_option_string(m_mpv, "watch-later-options", "start");
    } else {
        mpv_set_option_string(m_mpv, "save-position-on-quit", "no");
        mpv_set_option_string(m_mpv, "resume-playback", "no");
        mpv_set_option_string(m_mpv, "watch-later-options", "");
    }
    QString alang = s.value("audio/priority", "eng,kor,jpn,chi,spa").toString();
    mpv_set_option_string(m_mpv, "alang", alang.isEmpty() ? "eng,kor,jpn,chi,spa" : alang.toUtf8().constData());
    QString slang = s.value("subtitles/priority", "eng,kor,jpn,chi,spa").toString();
    mpv_set_option_string(m_mpv, "slang", slang.isEmpty() ? "eng,kor,jpn,chi,spa" : slang.toUtf8().constData());
    m_subPos = s.value("subtitles/verticalMargin", 100).toInt();

    // Signature neon green OSD styling
    mpv_set_option_string(m_mpv, "osd-color", "#00FF00");
    mpv_set_option_string(m_mpv, "osd-border-color", "#000000");
    mpv_set_option_string(m_mpv, "osd-border-size", "2");
    mpv_set_option_string(m_mpv, "osd-font-size", "28");
    mpv_set_option_string(m_mpv, "osd-align-x", "left");
    mpv_set_option_string(m_mpv, "osd-align-y", "top");
    mpv_set_option_string(m_mpv, "osd-margin-x", "24");
    mpv_set_option_string(m_mpv, "osd-margin-y", "24");
    mpv_set_option_string(m_mpv, "osd-font", "sans-serif");

    if (mpv_initialize(m_mpv) < 0) {
        std::cerr << "Failed to initialize mpv." << std::endl;
        return;
    }
    mpv_set_property_string(m_mpv, "cursor-autohide", "no");
    int64_t initSubPos = m_subPos;
    mpv_set_property_async(m_mpv, 0, "sub-pos", MPV_FORMAT_INT64, &initSubPos);

    // Observe core properties
    mpv_observe_property(m_mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 4, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 5, "mute", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 6, "speed", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 7, "media-title", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 8, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 9, "track-list", MPV_FORMAT_NODE);
    mpv_observe_property(m_mpv, 10, "chapter-list", MPV_FORMAT_NODE);
    mpv_observe_property(m_mpv, 11, "aid", MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 12, "sid", MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 13, "demuxer-cache-duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 14, "hwdec-current", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 15, "video-format", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 16, "audio-codec-name", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 17, "dwidth", MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 18, "dheight", MPV_FORMAT_INT64);

    loadBookmarks();
}

void MpvController::setWindowId(intptr_t wid) {
    if (m_mpv && wid != 0 && wid != m_wid) {
        m_wid = wid;
        int64_t w = wid;
        mpv_set_property(m_mpv, "wid", MPV_FORMAT_INT64, &w);
    }
}

void MpvController::processMpvEvents() {
    if (!m_mpv) return;

    while (true) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (!event || event->event_id == MPV_EVENT_NONE) break;

        if (event->event_id == MPV_EVENT_FILE_LOADED) {
            if (m_pendingSeek >= 0) {
                seek(m_pendingSeek, false);
                m_pendingSeek = -1.0;
                m_skipIntroTriggered = true;
            } else {
                double curPos = getPropertyDouble("time-pos");
                if (curPos >= m_skipIntro || curPos > 1.0) {
                    m_skipIntroTriggered = true;
                } else if (m_skipIntro > 0 && !m_skipIntroTriggered) {
                    seek(m_skipIntro, false);
                    m_skipIntroTriggered = true;
                }
            }
        } else if (event->event_id == MPV_EVENT_END_FILE) {
            auto *end = static_cast<mpv_event_end_file*>(event->data);
            if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                QString errStr = QString::fromUtf8(mpv_error_string(end->error));
                emit loadFailed(m_currentFile, errStr);
            }
        } else if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
            auto *prop = static_cast<mpv_event_property*>(event->data);
            if (!prop || !prop->data) continue;

            if (strcmp(prop->name, "time-pos") == 0) {
                m_currentTime = *static_cast<double*>(prop->data);
                emit timeChanged(m_currentTime);
                checkAbRepeat(m_currentTime);
                checkSkipIntervals(m_currentTime);
            } else if (strcmp(prop->name, "duration") == 0) {
                m_duration = *static_cast<double*>(prop->data);
                emit durationChanged(m_duration);
            } else if (strcmp(prop->name, "pause") == 0) {
                m_isPaused = *static_cast<int*>(prop->data);
                emit playStateChanged(!m_isPaused);
            } else if (strcmp(prop->name, "volume") == 0) {
                m_volume = *static_cast<double*>(prop->data);
                emit volumeChanged(m_volume);
            } else if (strcmp(prop->name, "mute") == 0) {
                m_muted = *static_cast<int*>(prop->data);
                emit muteChanged(m_muted);
            } else if (strcmp(prop->name, "speed") == 0) {
                m_speed = *static_cast<double*>(prop->data);
                emit speedChanged(m_speed);
            } else if (strcmp(prop->name, "media-title") == 0) {
                const char *t = *static_cast<const char**>(prop->data);
                if (t) emit titleChanged(QString::fromUtf8(t));
            } else if (strcmp(prop->name, "eof-reached") == 0) {
                int eof = *static_cast<int*>(prop->data);
                if (eof && !m_finishEmitted) {
                    m_finishEmitted = true;
                    emit playbackFinished();
                } else if (!eof) {
                    m_finishEmitted = false;
                }
            } else if (strcmp(prop->name, "track-list") == 0) {
                emit tracksChanged();
                m_hwdecCurrent = getPropertyString("hwdec-current");
                m_videoFormat = getPropertyString("video-format");
                m_audioFormat = getPropertyString("audio-codec-name");
                int64_t dw = 0, dh = 0;
                if (mpv_get_property(m_mpv, "dwidth", MPV_FORMAT_INT64, &dw) >= 0 && dw > 0) {
                    m_videoWidth = static_cast<int>(dw);
                }
                if (mpv_get_property(m_mpv, "dheight", MPV_FORMAT_INT64, &dh) >= 0 && dh > 0) {
                    m_videoHeight = static_cast<int>(dh);
                }
                if (!m_currentFile.isEmpty() && m_videoWidth > 0 && m_videoHeight > 0) {
                    emit videoDimensionsChanged(m_videoWidth, m_videoHeight);
                }
                emit mediaPropertiesChanged();

                // Automatically select first subtitle if available and none currently active
                if (m_subVisible) {
                    auto tracks = getTracks();
                    bool hasSelectedSub = false;
                    int firstSubId = -1;
                    for (const auto &t : tracks) {
                        if (t.type == "sub") {
                            if (firstSubId == -1) firstSubId = t.id;
                            if (t.isSelected) hasSelectedSub = true;
                        }
                    }
                    if (!hasSelectedSub && firstSubId > 0) {
                        setSubtitleTrack(firstSubId, false);
                    }
                }
            } else if (strcmp(prop->name, "chapter-list") == 0) {
                emit chaptersChanged();
            } else if (strcmp(prop->name, "aid") == 0) {
                m_currentAudioTrack = static_cast<int>(*static_cast<int64_t*>(prop->data));
            } else if (strcmp(prop->name, "sid") == 0) {
                m_currentSubTrack = static_cast<int>(*static_cast<int64_t*>(prop->data));
            } else if (strcmp(prop->name, "demuxer-cache-duration") == 0) {
                double cacheDur = *static_cast<double*>(prop->data);
                if (m_duration > 0.0) {
                    double ratio = std::clamp((m_currentTime + cacheDur) / m_duration, 0.0, 1.0);
                    emit cacheChanged(ratio);
                }
            } else if (strcmp(prop->name, "hwdec-current") == 0) {
                const char *val = prop->data ? *static_cast<char**>(prop->data) : nullptr;
                m_hwdecCurrent = val ? QString::fromUtf8(val) : "";
                emit mediaPropertiesChanged();
            } else if (strcmp(prop->name, "video-format") == 0) {
                const char *val = prop->data ? *static_cast<char**>(prop->data) : nullptr;
                m_videoFormat = val ? QString::fromUtf8(val) : "";
                emit mediaPropertiesChanged();
            } else if (strcmp(prop->name, "audio-codec-name") == 0) {
                const char *val = prop->data ? *static_cast<char**>(prop->data) : nullptr;
                m_audioFormat = val ? QString::fromUtf8(val) : "";
                emit mediaPropertiesChanged();
            } else if (strcmp(prop->name, "dwidth") == 0) {
                m_videoWidth = static_cast<int>(*static_cast<int64_t*>(prop->data));
                if (!m_currentFile.isEmpty() && m_videoWidth > 0 && m_videoHeight > 0) {
                    emit videoDimensionsChanged(m_videoWidth, m_videoHeight);
                }
            } else if (strcmp(prop->name, "dheight") == 0) {
                m_videoHeight = static_cast<int>(*static_cast<int64_t*>(prop->data));
                if (!m_currentFile.isEmpty() && m_videoWidth > 0 && m_videoHeight > 0) {
                    emit videoDimensionsChanged(m_videoWidth, m_videoHeight);
                }
            }
        }
    }
}

void MpvController::setResumeEnabled(bool enabled) {
    m_resumeEnabled = enabled;
    if (m_mpv) {
        if (enabled) {
            setPropertyString("save-position-on-quit", "yes");
            setPropertyString("resume-playback", "yes");
            setPropertyString("watch-later-options", "start");
        } else {
            setPropertyString("save-position-on-quit", "no");
            setPropertyString("resume-playback", "no");
            setPropertyString("watch-later-options", "");
        }
    }
}

void MpvController::loadFile(const QString &pathOrUrl) {
    if (!m_mpv || pathOrUrl.isEmpty()) return;
    m_currentFile = pathOrUrl;
    clearAbRepeat(false);
    m_abSeeking = false;
    m_skipIntroTriggered = false;
    m_skipOutroTriggered = false;
    m_finishEmitted = false;

    // Reset aspect ratio override to Auto (-1) so video is never stretched
    mpv_set_property_string(m_mpv, "video-aspect-override", "-1");
    m_aspectRatioIdx = 0;

    // Reset audio track to auto so invalid saved tracks don't mute audio
    mpv_set_property_string(m_mpv, "aid", "auto");

    // Reapply subtitle vertical position / margin
    int64_t sp = m_subPos;
    mpv_set_property_async(m_mpv, 0, "sub-pos", MPV_FORMAT_INT64, &sp);

    // Cleanly re-apply video filters if 3D is active
    updateVideoFilters();

    QByteArray ba = pathOrUrl.toUtf8();
    const char *cmd[] = {"loadfile", ba.constData(), nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    // keep-open=yes pauses libmpv at EOF; explicitly resume so auto-play / next files start playing
    int pauseFlag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &pauseFlag);
}

void MpvController::play() {
    if (m_mpv && m_isPaused) {
        if (m_finishEmitted) {
            seek(0, false);
            m_finishEmitted = false;
        }
        int flag = 0;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvController::pause() {
    if (m_mpv && !m_isPaused) {
        int flag = 1;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvController::togglePause() {
    if (m_mpv) {
        if (m_finishEmitted) {
            seek(0, false);
            m_finishEmitted = false;
            int flag = 0;
            mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
            return;
        }
        int flag = m_isPaused ? 0 : 1;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvController::stop() {
    m_currentFile.clear();
    m_finishEmitted = false;
    m_videoWidth = 0;
    m_videoHeight = 0;
    m_currentTime = 0.0;
    m_duration = 0.0;
    emit cacheChanged(0.0);
    if (m_mpv) {
        const char *cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::seek(double seconds, bool relative) {
    if (!m_mpv) return;
    m_skipOutroTriggered = false;
    if (!relative || seconds > 0) m_finishEmitted = false;
    QString mode = relative ? "relative" : "absolute";
    QString sStr = QString::number(seconds);
    QByteArray sBa = sStr.toUtf8();
    QByteArray mBa = mode.toUtf8();
    const char *cmd[] = {"seek", sBa.constData(), mBa.constData(), nullptr};
    mpv_command_async(m_mpv, 0, cmd);
}

void MpvController::frameStep() {
    if (m_mpv) {
        const char *cmd[] = {"frame-step", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::frameBackStep() {
    if (m_mpv) {
        const char *cmd[] = {"frame-back-step", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::setSpeed(double speed) {
    if (m_mpv) {
        speed = std::clamp(speed, 0.1, 16.0);
        mpv_set_property_async(m_mpv, 0, "speed", MPV_FORMAT_DOUBLE, &speed);
        showOsdMessage(QString("Speed: %1x").arg(speed, 0, 'f', 2));
    }
}

void MpvController::setVolume(double volume) {
    if (m_mpv) {
        volume = std::clamp(volume, 0.0, static_cast<double>(m_maxVolume));
        mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &volume);
    }
}

void MpvController::setMaxVolume(int maxVol) {
    m_maxVolume = std::max(100, maxVol);
    if (m_mpv) {
        QByteArray ba = QByteArray::number(m_maxVolume);
        mpv_set_property_string(m_mpv, "volume-max", ba.constData());
    }
    if (m_volume > m_maxVolume) {
        setVolume(m_maxVolume);
    }
}

void MpvController::setMute(bool mute) {
    if (m_mpv) {
        int flag = mute ? 1 : 0;
        mpv_set_property_async(m_mpv, 0, "mute", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvController::toggleMute() {
    setMute(!m_muted);
}

void MpvController::setAbA() {
    m_abA = m_currentTime;
    if (m_abB && *m_abB <= *m_abA) m_abB.reset();
    emit abRepeatUpdated(m_abA.value_or(0.0), m_abB.value_or(0.0), m_abA.has_value(), m_abB.has_value());
    showOsdMessage(QString("A-B Repeat: A = %1s").arg(m_currentTime, 0, 'f', 1));
}

void MpvController::setAbB() {
    if (m_abA && m_currentTime > *m_abA) {
        m_abB = m_currentTime;
        emit abRepeatUpdated(*m_abA, *m_abB, true, true);
        showOsdMessage(QString("A-B Repeat: B = %1s (Active)").arg(m_currentTime, 0, 'f', 1));
    }
}

void MpvController::clearAbRepeat(bool showOsd) {
    m_abA.reset();
    m_abB.reset();
    emit abRepeatUpdated(0.0, 0.0, false, false);
    if (showOsd) {
        showOsdMessage("A-B Repeat: Off");
    }
}

void MpvController::cycleAbRepeat() {
    if (!m_abA) setAbA();
    else if (!m_abB) setAbB();
    else clearAbRepeat();
}

void MpvController::resetAbA() {
    m_abA.reset();
    emit abRepeatUpdated(0.0, m_abB.value_or(0.0), false, m_abB.has_value());
    showOsdMessage("A-B Repeat: Reset Point A");
}

void MpvController::resetAbB() {
    m_abB.reset();
    emit abRepeatUpdated(m_abA.value_or(0.0), 0.0, m_abA.has_value(), false);
    showOsdMessage("A-B Repeat: Reset Point B");
}

void MpvController::shiftAbA(double delta) {
    if (m_abA.has_value()) {
        m_abA = std::max(0.0, *m_abA + delta);
        emit abRepeatUpdated(*m_abA, m_abB.value_or(0.0), true, m_abB.has_value());
        showOsdMessage(QString("Point A: %1s").arg(*m_abA, 0, 'f', 2));
    }
}

void MpvController::shiftAbB(double delta) {
    if (m_abB.has_value()) {
        m_abB = std::max(0.0, *m_abB + delta);
        emit abRepeatUpdated(m_abA.value_or(0.0), *m_abB, m_abA.has_value(), true);
        showOsdMessage(QString("Point B: %1s").arg(*m_abB, 0, 'f', 2));
    }
}

void MpvController::shiftBothAb(double delta) {
    if (m_abA.has_value()) m_abA = std::max(0.0, *m_abA + delta);
    if (m_abB.has_value()) m_abB = std::max(0.0, *m_abB + delta);
    emit abRepeatUpdated(m_abA.value_or(0.0), m_abB.value_or(0.0), m_abA.has_value(), m_abB.has_value());
    showOsdMessage("Shifted A-B Section");
}

void MpvController::toggleAbRepeat() {
    if (m_abA.has_value() && m_abB.has_value()) {
        clearAbRepeat();
    } else {
        cycleAbRepeat();
    }
}

void MpvController::autoRepeatSubtitleSection() {
    double subStart = getPropertyDouble("sub-start");
    double subEnd = getPropertyDouble("sub-end");
    if (subEnd > subStart) {
        m_abA = subStart;
        m_abB = subEnd;
        emit abRepeatUpdated(*m_abA, *m_abB, true, true);
        seek(*m_abA, false);
        showOsdMessage(QString("Repeat Subtitle [%1s - %2s]").arg(*m_abA, 0, 'f', 1).arg(*m_abB, 0, 'f', 1));
    } else {
        showOsdMessage("No subtitle at current position");
    }
}

void MpvController::autoRepeatMarkerSection() {
    auto chaps = getChapters();
    if (!chaps.isEmpty()) {
        double cur = m_currentTime;
        int idx = -1;
        for (int i = 0; i < chaps.size(); ++i) {
            if (chaps[i].time <= cur && (i == chaps.size() - 1 || chaps[i+1].time > cur)) {
                idx = i;
                break;
            }
        }
        if (idx >= 0) {
            m_abA = chaps[idx].time;
            m_abB = (idx + 1 < chaps.size()) ? chaps[idx+1].time : m_duration;
            emit abRepeatUpdated(*m_abA, *m_abB, true, true);
            seek(*m_abA, false);
            showOsdMessage(QString("Repeat Chapter [%1]").arg(chaps[idx].title));
            return;
        }
    }
    showOsdMessage("No chapter marker at current position");
}

void MpvController::checkAbRepeat(double time) {
    if (m_abA && m_abB && *m_abB > *m_abA) {
        if (time >= *m_abB && !m_abSeeking) {
            m_abSeeking = true;
            seek(*m_abA, false);
        } else if (time < *m_abB - 0.5) {
            m_abSeeking = false;
        }
    }
}

void MpvController::checkSkipIntervals(double time) {
    if (m_skipIntro > 0 && m_duration > m_skipIntro && !m_skipIntroTriggered) {
        if (time < 1.0) {
            m_skipIntroTriggered = true;
            seek(m_skipIntro, false);
        } else {
            m_skipIntroTriggered = true;
        }
    }
    if (m_skipOutro > 0 && m_duration > m_skipOutro) {
        double outroPoint = m_duration - m_skipOutro;
        if (time >= outroPoint && !m_skipOutroTriggered) {
            m_skipOutroTriggered = true;
            seek(m_duration, false);
        } else if (time < outroPoint - 1.0) {
            m_skipOutroTriggered = false;
        }
    }
}

// Audio
void MpvController::setAudioPriority(const QString &priority) {
    m_audioPriority = priority;
    if (!priority.isEmpty()) {
        setPropertyString("alang", priority);
    }
}

void MpvController::setAudioDelay(double seconds) {
    if (m_mpv) {
        m_audioDelay = seconds;
        mpv_set_property_async(m_mpv, 0, "audio-delay", MPV_FORMAT_DOUBLE, &seconds);
        showOsdMessage(QString("Audio Delay: %1s").arg(seconds, 0, 'f', 2));
    }
}

void MpvController::setEqualizerBands(const QList<double> &bands) {
    if (bands.size() == 10) {
        m_eqBands = bands;
        updateAudioFilters();
    }
}

void MpvController::setEqualizerEnabled(bool enabled) {
    m_eqEnabled = enabled;
    updateAudioFilters();
}

void MpvController::setNormalizerEnabled(bool enabled) {
    m_normEnabled = enabled;
    updateAudioFilters();
}

void MpvController::setCrossfeedEnabled(bool enabled) {
    m_crossfeedEnabled = enabled;
    updateAudioFilters();
    showOsdMessage(enabled ? "Crossfeed (Headphones): ON" : "Crossfeed: OFF");
}

void MpvController::setAudioStretch(bool enabled) {
    m_audioStretch = enabled;
    updateAudioFilters();
}

void MpvController::setAudioDevice(const QString &device) {
    setPropertyString("audio-device", device);
}

void MpvController::setAudioSpdif(bool enabled) {
    if (m_mpv) {
        bool changed = (m_audioSpdif != enabled);
        m_audioSpdif = enabled;
        mpv_set_property_string(m_mpv, "audio-spdif", enabled ? "ac3,dts,eac3" : "");
        if (changed) {
            showOsdMessage(enabled ? "S/PDIF Pass-through: ON" : "S/PDIF Pass-through: OFF");
        }
    }
}

void MpvController::applyEqualizerPreset(const QString &presetName) {
    if (presetName == "Flat") {
        m_eqBands = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    } else if (presetName == "Rock") {
        m_eqBands = {4.5, 3.5, 2.0, 0.0, -1.0, 1.0, 2.5, 3.5, 4.0, 4.5};
    } else if (presetName == "Pop") {
        m_eqBands = {-1.0, 1.0, 3.0, 4.0, 3.5, 1.5, -0.5, -1.0, -1.0, -1.0};
    } else if (presetName == "Jazz") {
        m_eqBands = {3.0, 2.0, 1.0, 1.5, -1.0, -1.0, 0.0, 1.5, 2.5, 3.5};
    } else if (presetName == "Classical") {
        m_eqBands = {4.0, 3.0, 2.5, 2.0, -1.0, -1.0, 0.0, 2.0, 3.0, 3.5};
    } else if (presetName == "Bass Boost") {
        m_eqBands = {6.0, 5.5, 4.5, 3.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    } else if (presetName == "Vocal") {
        m_eqBands = {-2.0, -2.0, -1.0, 2.0, 4.5, 4.5, 3.0, 1.0, 0.0, -1.0};
    }
    m_eqEnabled = true;
    updateAudioFilters();
    showOsdMessage(QString("EQ Preset: %1").arg(presetName));
}

void MpvController::updateAudioFilters() {
    if (!m_mpv) return;
    QStringList filters;

    if (m_eqEnabled) {
        int freqs[10] = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
        QStringList entries;
        for (int i = 0; i < 10; ++i) {
            entries << QString("entry(%1,%2)").arg(freqs[i]).arg(m_eqBands[i], 0, 'f', 2);
        }
        filters << QString("lavfi=[firequalizer=gain_entry='%1']").arg(entries.join(";"));
    }

    if (m_normEnabled) {
        filters << "lavfi=[dynaudnorm=f=150:g=15]";
    }

    if (m_crossfeedEnabled) {
        filters << "lavfi=[bs2b=profile=default]";
    }

    if (m_crystality) {
        filters << "lavfi=[crystalizer=i=2.0]";
    }

    if (m_noiseReduction) {
        filters << "lavfi=[afftdn=nr=12:nf=-25]";
    }

    if (m_reverb) {
        filters << "lavfi=[aecho=0.8:0.88:60:0.4]";
    }

    if (m_voiceRemoval) {
        filters << "lavfi=[stereotools=mlev=0.0]";
    }

    if (m_voiceEmphasis) {
        filters << "lavfi=[equalizer=f=1500:t=q:w=1:g=6]";
    }

    if (m_swapStereo) {
        filters << "lavfi=[channelmap=map=FL-FR|FR-FL]";
    }

    if (m_audioTransform) {
        filters << "lavfi=[highpass=f=200,lowpass=f=3500]";
    }

    if (m_audioStretch) {
        if (std::abs(m_audioPitch - 1.0) > 0.01) {
            filters << QString("lavfi=[rubberband=pitch=%1]").arg(m_audioPitch, 0, 'f', 2);
        } else {
            filters << "scaletempo2";
        }
    }

    QByteArray afStr = filters.join(",").toUtf8();
    mpv_set_property_string(m_mpv, "af", afStr.constData());
}

void MpvController::toggleCrystality() {
    m_crystality = !m_crystality;
    updateAudioFilters();
    showOsdMessage(m_crystality ? "Crystality: ON" : "Crystality: OFF");
}

void MpvController::toggleNoiseReduction() {
    m_noiseReduction = !m_noiseReduction;
    updateAudioFilters();
    showOsdMessage(m_noiseReduction ? "Audio Noise Reduction: ON" : "Audio Noise Reduction: OFF");
}

void MpvController::toggleReverb() {
    m_reverb = !m_reverb;
    updateAudioFilters();
    showOsdMessage(m_reverb ? "Reverb Effect: ON" : "Reverb Effect: OFF");
}

void MpvController::toggleVoiceRemoval() {
    m_voiceRemoval = !m_voiceRemoval;
    updateAudioFilters();
    showOsdMessage(m_voiceRemoval ? "Voice Removal: ON" : "Voice Removal: OFF");
}

void MpvController::toggleVoiceEmphasis() {
    m_voiceEmphasis = !m_voiceEmphasis;
    updateAudioFilters();
    showOsdMessage(m_voiceEmphasis ? "Voice Emphasis: ON" : "Voice Emphasis: OFF");
}

void MpvController::toggleSwapStereo() {
    m_swapStereo = !m_swapStereo;
    updateAudioFilters();
    showOsdMessage(m_swapStereo ? "Swap Stereo Channels: ON" : "Swap Stereo Channels: OFF");
}

void MpvController::toggleAudioTransform() {
    m_audioTransform = !m_audioTransform;
    updateAudioFilters();
    showOsdMessage(m_audioTransform ? "Audio Voice Clarity Filter: ON" : "Audio Voice Clarity Filter: OFF");
}

void MpvController::adjustPitch(double delta) {
    m_audioPitch = std::clamp(m_audioPitch + delta, 0.5, 2.0);
    updateAudioFilters();
    showOsdMessage(QString("Audio Pitch: %1x").arg(m_audioPitch, 0, 'f', 2));
}

void MpvController::resetPitch() {
    m_audioPitch = 1.0;
    updateAudioFilters();
    showOsdMessage("Audio Pitch: Normal");
}

// Subtitles
void MpvController::setSubDelay(double seconds) {
    if (m_mpv) {
        m_subDelay = seconds;
        mpv_set_property_async(m_mpv, 0, "sub-delay", MPV_FORMAT_DOUBLE, &seconds);
        showOsdMessage(QString("Subtitle Delay: %1s").arg(seconds, 0, 'f', 2));
        emit subDelayChanged(seconds);
    }
}

void MpvController::setSubVisibility(bool visible) {
    if (m_mpv) {
        int flag = visible ? 1 : 0;
        mpv_set_property_async(m_mpv, 0, "sub-visibility", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvController::setSubFontSize(int size) {
    if (m_mpv) {
        m_subFontSize = size;
        int64_t s = size;
        mpv_set_property_async(m_mpv, 0, "sub-font-size", MPV_FORMAT_INT64, &s);
        emit subFontSizeChanged(size);
    }
}

void MpvController::setSubPos(int pos) {
    m_subPos = std::clamp(pos, 0, 150);
    if (m_mpv) {
        int64_t p = m_subPos;
        mpv_set_property_async(m_mpv, 0, "sub-pos", MPV_FORMAT_INT64, &p);
        emit subPosChanged(m_subPos);
    }
    QSettings s("PetPlayerLinux", "PetPlayer");
    s.setValue("subtitles/verticalMargin", m_subPos);
}

void MpvController::setSubtitleFont(const QString &fontFamily) {
    setPropertyString("sub-font", fontFamily);
}

void MpvController::setSubtitleColor(const QString &hexColor) {
    setPropertyString("sub-color", hexColor);
}

void MpvController::setSubtitleBorderColor(const QString &hexColor) {
    setPropertyString("sub-border-color", hexColor);
}

void MpvController::setSubtitleAlignment(const QString &align) {
    setPropertyString("sub-align-y", align);
}

void MpvController::setSubtitlePriority(const QString &priority) {
    if (!priority.isEmpty()) {
        setPropertyString("slang", priority);
    }
}

void MpvController::loadExternalSub(const QString &subPath) {
    if (m_mpv && !subPath.isEmpty()) {
        QByteArray ba = subPath.toUtf8();
        const char *cmd[] = {"sub-add", ba.constData(), "select", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
        showOsdMessage(QString("Loaded Subtitle: %1").arg(QFileInfo(subPath).fileName()));
    }
}

void MpvController::toggleSubVisibility() {
    m_subVisible = !m_subVisible;
    setSubVisibility(m_subVisible);
    showOsdMessage(m_subVisible ? "Subtitles: ON" : "Subtitles: OFF");
}

void MpvController::adjustSubFontSize(int delta) {
    m_subFontSize = std::clamp(m_subFontSize + delta, 12, 120);
    setSubFontSize(m_subFontSize);
    showOsdMessage(QString("Subtitle Font Size: %1").arg(m_subFontSize));
}

void MpvController::adjustSubPos(int delta) {
    m_subPos = std::clamp(m_subPos + delta, 0, 150);
    setSubPos(m_subPos);
    QSettings s("PetPlayerLinux", "PetPlayer");
    s.setValue("subtitles/verticalMargin", m_subPos);
    showOsdMessage(QString("Subtitle Position: %1%").arg(m_subPos));
}

void MpvController::setSubBold(bool bold) {
    m_subBold = bold;
    if (m_mpv) {
        mpv_set_property_string(m_mpv, "sub-bold", bold ? "yes" : "no");
        showOsdMessage(bold ? "Subtitle Bold: ON" : "Subtitle Bold: OFF");
    }
}

void MpvController::toggleSubBold() {
    setSubBold(!m_subBold);
}

void MpvController::stepSubtitle(int direction) {
    if (m_mpv) {
        QString dirStr = QString::number(direction);
        QByteArray ba = dirStr.toUtf8();
        const char *cmd[] = {"sub-step", ba.constData(), nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::seekKeyframe(int direction) {
    if (m_mpv) {
        QString sec = QString::number(direction > 0 ? 5 : -5);
        QByteArray ba = sec.toUtf8();
        const char *cmd[] = {"seek", ba.constData(), "relative+keyframes", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
        showOsdMessage(direction > 0 ? "Next Keyframe" : "Previous Keyframe");
    }
}

void MpvController::reloadSubtitle() {
    if (m_mpv) {
        const char *cmd[] = {"sub-reload", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
        showOsdMessage("Reloaded Subtitle");
    }
}

void MpvController::saveSubtitleCopy() {
    if (m_currentFile.isEmpty() || !m_mpv) return;

    int64_t count = 0;
    if (mpv_get_property(m_mpv, "track-list/count", MPV_FORMAT_INT64, &count) < 0 || count <= 0) {
        showOsdMessage("No subtitle track available to save");
        return;
    }

    int chosenTrackIdx = -1;
    bool chosenIsExternal = false;
    QString externalPath;
    int64_t ffIndex = -1;

    // First pass: find currently selected subtitle track
    for (int i = 0; i < count; ++i) {
        QString base = QString("track-list/%1/").arg(i);
        char *typeStr = mpv_get_property_string(m_mpv, (base + "type").toUtf8().constData());
        if (!typeStr) continue;
        bool isSub = (strcmp(typeStr, "sub") == 0);
        mpv_free(typeStr);
        if (!isSub) continue;

        int flag = 0;
        if (mpv_get_property(m_mpv, (base + "selected").toUtf8().constData(), MPV_FORMAT_FLAG, &flag) >= 0 && flag != 0) {
            chosenTrackIdx = i;
            break;
        }
        if (chosenTrackIdx == -1) {
            chosenTrackIdx = i; // fallback to first subtitle track found
        }
    }

    if (chosenTrackIdx == -1) {
        showOsdMessage("No subtitle track available to save");
        return;
    }

    QString base = QString("track-list/%1/").arg(chosenTrackIdx);
    int extFlag = 0;
    if (mpv_get_property(m_mpv, (base + "external").toUtf8().constData(), MPV_FORMAT_FLAG, &extFlag) >= 0) {
        chosenIsExternal = (extFlag != 0);
    }
    if (chosenIsExternal) {
        char *extStr = mpv_get_property_string(m_mpv, (base + "external-filename").toUtf8().constData());
        if (extStr) {
            externalPath = QString::fromUtf8(extStr);
            mpv_free(extStr);
        }
    }
    mpv_get_property(m_mpv, (base + "ff-index").toUtf8().constData(), MPV_FORMAT_INT64, &ffIndex);

    QFileInfo fi(m_currentFile);
    QString targetSub = fi.absolutePath() + "/" + fi.completeBaseName() + ".srt";

    if (chosenIsExternal && !externalPath.isEmpty() && QFile::exists(externalPath)) {
        if (QFileInfo(externalPath).canonicalFilePath() == QFileInfo(targetSub).canonicalFilePath()) {
            targetSub = fi.absolutePath() + "/" + fi.completeBaseName() + "_copy.srt";
        }
        QFile::remove(targetSub);
        if (QFile::copy(externalPath, targetSub)) {
            showOsdMessage(QString("Saved Subtitle: %1").arg(QFileInfo(targetSub).fileName()));
        } else {
            showOsdMessage("Failed to save subtitle copy");
        }
        return;
    }

    // Embedded track: extract with optional ffmpeg CLI
    QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) {
        showOsdMessage("Install ffmpeg to extract embedded subtitle tracks");
        return;
    }

    auto *proc = new QProcess(this);
    QStringList args;
    if (ffIndex >= 0) {
        args = {"-y", "-i", m_currentFile, "-map", QString("0:%1").arg(ffIndex), targetSub};
    } else {
        args = {"-y", "-i", m_currentFile, "-map", "0:s:0", targetSub};
    }

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [this, proc, targetSub](int exitCode, QProcess::ExitStatus exitStatus) {
        proc->deleteLater();
        if (exitStatus == QProcess::NormalExit && exitCode == 0 && QFile::exists(targetSub) && QFileInfo(targetSub).size() > 0) {
            showOsdMessage(QString("Saved Subtitle: %1").arg(QFileInfo(targetSub).fileName()));
        } else {
            if (QFile::exists(targetSub) && QFileInfo(targetSub).size() == 0) {
                QFile::remove(targetSub);
            }
            showOsdMessage("Failed to extract subtitle track");
        }
    });

    proc->start(ffmpeg, args);
}

// Tracks
QList<TrackInfo> MpvController::getTracks() const {
    QList<TrackInfo> list;
    if (!m_mpv) return list;

    int64_t count = 0;
    if (mpv_get_property(m_mpv, "track-list/count", MPV_FORMAT_INT64, &count) >= 0 && count > 0) {
        for (int i = 0; i < count; ++i) {
            TrackInfo t;
            int64_t id = 0;
            char *propStr = nullptr;
            int flag = 0;
            int64_t intVal = 0;

            QString base = QString("track-list/%1/").arg(i);

            if (mpv_get_property(m_mpv, (base + "id").toUtf8().constData(), MPV_FORMAT_INT64, &id) >= 0)
                t.id = static_cast<int>(id);

            propStr = mpv_get_property_string(m_mpv, (base + "type").toUtf8().constData());
            if (propStr) { t.type = QString::fromUtf8(propStr); mpv_free(propStr); }

            propStr = mpv_get_property_string(m_mpv, (base + "title").toUtf8().constData());
            if (propStr) { t.title = QString::fromUtf8(propStr); mpv_free(propStr); }

            propStr = mpv_get_property_string(m_mpv, (base + "lang").toUtf8().constData());
            if (propStr) { t.lang = QString::fromUtf8(propStr); mpv_free(propStr); }

            propStr = mpv_get_property_string(m_mpv, (base + "codec").toUtf8().constData());
            if (propStr) { t.codec = QString::fromUtf8(propStr); mpv_free(propStr); }

            if (mpv_get_property(m_mpv, (base + "selected").toUtf8().constData(), MPV_FORMAT_FLAG, &flag) >= 0)
                t.isSelected = (flag != 0);

            if (mpv_get_property(m_mpv, (base + "default").toUtf8().constData(), MPV_FORMAT_FLAG, &flag) >= 0)
                t.isDefault = (flag != 0);

            if (mpv_get_property(m_mpv, (base + "forced").toUtf8().constData(), MPV_FORMAT_FLAG, &flag) >= 0)
                t.isForced = (flag != 0);

            if (mpv_get_property(m_mpv, (base + "external").toUtf8().constData(), MPV_FORMAT_FLAG, &flag) >= 0)
                t.isExternal = (flag != 0);

            if (mpv_get_property(m_mpv, (base + "demux-samplerate").toUtf8().constData(), MPV_FORMAT_INT64, &intVal) >= 0)
                t.samplerate = static_cast<int>(intVal);

            if (mpv_get_property(m_mpv, (base + "demux-channel-count").toUtf8().constData(), MPV_FORMAT_INT64, &intVal) >= 0)
                t.channels = static_cast<int>(intVal);

            if (mpv_get_property(m_mpv, (base + "demux-bitrate").toUtf8().constData(), MPV_FORMAT_INT64, &intVal) >= 0)
                t.bitrate = static_cast<int>(intVal);

            list.append(t);
        }
        return list;
    }

    mpv_node node;
    if (mpv_get_property(m_mpv, "track-list", MPV_FORMAT_NODE, &node) >= 0) {
        if (node.format == MPV_FORMAT_NODE_ARRAY) {
            for (int i = 0; i < node.u.list->num; ++i) {
                mpv_node elem = node.u.list->values[i];
                if (elem.format == MPV_FORMAT_NODE_MAP) {
                    TrackInfo t;
                    for (int j = 0; j < elem.u.list->num; ++j) {
                        const char *k = elem.u.list->keys[j];
                        mpv_node val = elem.u.list->values[j];
                        if (strcmp(k, "id") == 0 && val.format == MPV_FORMAT_INT64) t.id = static_cast<int>(val.u.int64);
                        else if (strcmp(k, "type") == 0 && val.format == MPV_FORMAT_STRING) t.type = QString::fromUtf8(val.u.string);
                        else if (strcmp(k, "title") == 0 && val.format == MPV_FORMAT_STRING) t.title = QString::fromUtf8(val.u.string);
                        else if (strcmp(k, "lang") == 0 && val.format == MPV_FORMAT_STRING) t.lang = QString::fromUtf8(val.u.string);
                        else if (strcmp(k, "codec") == 0 && val.format == MPV_FORMAT_STRING) t.codec = QString::fromUtf8(val.u.string);
                        else if (strcmp(k, "selected") == 0 && val.format == MPV_FORMAT_FLAG) t.isSelected = val.u.flag;
                        else if (strcmp(k, "default") == 0 && val.format == MPV_FORMAT_FLAG) t.isDefault = val.u.flag;
                        else if (strcmp(k, "forced") == 0 && val.format == MPV_FORMAT_FLAG) t.isForced = val.u.flag;
                        else if (strcmp(k, "external") == 0 && val.format == MPV_FORMAT_FLAG) t.isExternal = val.u.flag;
                        else if (strcmp(k, "demux-samplerate") == 0 && val.format == MPV_FORMAT_INT64) t.samplerate = static_cast<int>(val.u.int64);
                        else if (strcmp(k, "demux-channel-count") == 0 && val.format == MPV_FORMAT_INT64) t.channels = static_cast<int>(val.u.int64);
                        else if (strcmp(k, "demux-bitrate") == 0 && val.format == MPV_FORMAT_INT64) t.bitrate = static_cast<int>(val.u.int64);
                        else if (strcmp(k, "external-filename") == 0 && val.format == MPV_FORMAT_STRING) t.externalFilename = QString::fromUtf8(val.u.string);
                    }
                    list.append(t);
                }
            }
        }
        mpv_free_node_contents(&node);
    }
    return list;
}

void MpvController::setAudioTrack(int id) {
    if (m_mpv) {
        if (id <= 0) {
            mpv_set_property_string(m_mpv, "aid", "no");
            m_currentAudioTrack = 0;
            showOsdMessage("Audio: Off");
        } else {
            int64_t trackId = id;
            mpv_set_property_async(m_mpv, 0, "aid", MPV_FORMAT_INT64, &trackId);
            m_currentAudioTrack = id;
            showOsdMessage(QString("Audio Track: %1").arg(id));
        }
    }
}

void MpvController::cycleAudioTrack() {
    if (m_mpv) {
        const char *cmd[] = {"cycle", "aid", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::setSubtitleTrack(int id, bool showOsd) {
    if (m_mpv) {
        if (id <= 0) {
            mpv_set_property_string(m_mpv, "sid", "no");
            m_currentSubTrack = 0;
            if (showOsd) showOsdMessage("Subtitles: Off");
        } else {
            int64_t trackId = id;
            mpv_set_property_async(m_mpv, 0, "sid", MPV_FORMAT_INT64, &trackId);
            m_currentSubTrack = id;
            if (showOsd) showOsdMessage(QString("Subtitle Track: %1").arg(id));
        }
    }
}

void MpvController::cycleSubtitleTrack() {
    if (m_mpv) {
        const char *cmd[] = {"cycle", "sid", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::setSecondarySubtitleTrack(int id) {
    if (m_mpv) {
        int64_t trackId = id;
        mpv_set_property_async(m_mpv, 0, "secondary-sid", MPV_FORMAT_INT64, &trackId);
        showOsdMessage(QString("Secondary Subtitle: %1").arg(id));
    }
}

void MpvController::setVideoTrack(int id) {
    if (m_mpv) {
        int64_t trackId = id;
        mpv_set_property_async(m_mpv, 0, "vid", MPV_FORMAT_INT64, &trackId);
    }
}

void MpvController::cycleVideoTrack() {
    if (m_mpv) {
        const char *cmd[] = {"cycle", "vid", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
        showOsdMessage("Cycled Video Stream");
    }
}

// Video Geometry & Enhancements
void MpvController::setColorControls(int brightness, int contrast, int saturation, int hue) {
    if (!m_mpv) return;
    m_brightness = brightness;
    m_contrast = contrast;
    m_saturation = saturation;
    m_hue = hue;
    int64_t b = brightness, c = contrast, s = saturation, h = hue;
    mpv_set_property_async(m_mpv, 0, "brightness", MPV_FORMAT_INT64, &b);
    mpv_set_property_async(m_mpv, 0, "contrast", MPV_FORMAT_INT64, &c);
    mpv_set_property_async(m_mpv, 0, "saturation", MPV_FORMAT_INT64, &s);
    mpv_set_property_async(m_mpv, 0, "hue", MPV_FORMAT_INT64, &h);
    emit colorControlsChanged(brightness, contrast, saturation, hue);
}

void MpvController::resetColorControls() {
    m_brightness = 0;
    m_contrast = 0;
    m_saturation = 0;
    m_hue = 0;
    setColorControls(0, 0, 0, 0);
    showOsdMessage("Video Color Reset");
}

void MpvController::adjustBrightness(int delta) {
    m_brightness = std::clamp(m_brightness + delta, -100, 100);
    setColorControls(m_brightness, m_contrast, m_saturation, m_hue);
    showOsdMessage(QString("Brightness: %1%").arg(m_brightness));
}

void MpvController::adjustContrast(int delta) {
    m_contrast = std::clamp(m_contrast + delta, -100, 100);
    setColorControls(m_brightness, m_contrast, m_saturation, m_hue);
    showOsdMessage(QString("Contrast: %1%").arg(m_contrast));
}

void MpvController::adjustSaturation(int delta) {
    m_saturation = std::clamp(m_saturation + delta, -100, 100);
    setColorControls(m_brightness, m_contrast, m_saturation, m_hue);
    showOsdMessage(QString("Saturation: %1%").arg(m_saturation));
}

void MpvController::adjustHue(int delta) {
    m_hue = std::clamp(m_hue + delta, -100, 100);
    setColorControls(m_brightness, m_contrast, m_saturation, m_hue);
    showOsdMessage(QString("Hue: %1%").arg(m_hue));
}

void MpvController::toggleColorControls() {
    m_colorEnabled = !m_colorEnabled;
    if (!m_colorEnabled) {
        m_savedBrightness = m_brightness;
        m_savedContrast = m_contrast;
        m_savedSaturation = m_saturation;
        m_savedHue = m_hue;
        setColorControls(0, 0, 0, 0);
        showOsdMessage("Color Controls: Disabled (Default)");
    } else {
        m_brightness = m_savedBrightness;
        m_contrast = m_savedContrast;
        m_saturation = m_savedSaturation;
        m_hue = m_savedHue;
        setColorControls(m_brightness, m_contrast, m_saturation, m_hue);
        showOsdMessage("Color Controls: Restored");
    }
}

void MpvController::setRotation(int degrees) {
    if (m_mpv) {
        m_rotation = degrees % 360;
        int64_t rot = m_rotation;
        mpv_set_property_async(m_mpv, 0, "video-rotate", MPV_FORMAT_INT64, &rot);
        showOsdMessage(QString("Rotation: %1°").arg(degrees));
    }
}

void MpvController::cycleRotation() {
    m_rotation = (m_rotation + 90) % 360;
    setRotation(m_rotation);
}

void MpvController::setDeinterlace(const QString &mode) {
    if (m_mpv) {
        setPropertyString("deinterlace", mode);
        showOsdMessage(QString("Deinterlace: %1").arg(mode));
    }
}

void MpvController::cycleDeinterlace() {
    QString cur = getPropertyString("deinterlace");
    QString next = (cur == "yes") ? "no" : "yes";
    setDeinterlace(next);
}

void MpvController::setAspectRatio(const QString &aspect) {
    if (m_mpv) {
        setPropertyString("video-aspect-override", aspect);
        showOsdMessage(QString("Aspect Ratio: %1").arg(aspect == "-1" ? "Auto" : aspect));
    }
}

void MpvController::cycleAspectRatio() {
    static const QStringList modes = {"-1", "16:9", "4:3", "16:10", "1.85:1", "2.35:1"};
    m_aspectRatioIdx = (m_aspectRatioIdx + 1) % modes.size();
    setAspectRatio(modes[m_aspectRatioIdx]);
}

void MpvController::setFlipHorizontal(bool flip) {
    m_hflip = flip;
    updateVideoFilters();
    showOsdMessage(flip ? "Flip Horizontal: ON" : "Flip Horizontal: OFF");
}

void MpvController::toggleFlipHorizontal() {
    setFlipHorizontal(!m_hflip);
}

void MpvController::setFlipVertical(bool flip) {
    m_vflip = flip;
    updateVideoFilters();
    showOsdMessage(flip ? "Flip Vertical: ON" : "Flip Vertical: OFF");
}

void MpvController::toggleFlipVertical() {
    setFlipVertical(!m_vflip);
}

void MpvController::setDeband(bool enabled) {
    m_deband = enabled;
    updateVideoFilters();
    showOsdMessage(enabled ? "Deband Filter: ON" : "Deband Filter: OFF");
}

void MpvController::toggleDeband() {
    setDeband(!m_deband);
}

void MpvController::setSharpen(bool enabled) {
    m_sharpen = enabled;
    updateVideoFilters();
    showOsdMessage(enabled ? "Sharpen: ON" : "Sharpen: OFF");
}

void MpvController::toggleSharpen() {
    setSharpen(!m_sharpen);
}

void MpvController::setHdrToneMapping(const QString &mode) {
    if (m_mpv) {
        setPropertyString("tone-mapping", mode);
        showOsdMessage(QString("HDR Tone-Mapping: %1").arg(mode));
    }
}

void MpvController::setScalingAlgorithm(const QString &scale) {
    if (m_mpv) {
        setPropertyString("scale", scale);
        showOsdMessage(QString("Scaler: %1").arg(scale));
    }
}

void MpvController::setHwDec(const QString &hwdec) {
    if (m_mpv) {
        m_hwdecConfig = hwdec;
        setPropertyString("hwdec", hwdec);
        m_hwdecCurrent = (hwdec == "no" ? "" : hwdec);
        emit mediaPropertiesChanged();
        showOsdMessage(QString("Hardware Decoder: %1").arg(hwdec));
    }
}

void MpvController::toggleHwDec() {
    if (isHardwareDecoding()) {
        setHwDec("no");
    } else {
        setHwDec("auto-safe");
    }
}

void MpvController::set3dEnabled(bool enabled) {
    m_3dEnabled = enabled;
    updateVideoFilters();
    if (!m_3dEnabled) {
        mpv_set_property_string(m_mpv, "video-aspect-override", "-1");
        showOsdMessage("3D Mode: OFF");
    } else {
        showOsdMessage(QString("3D Mode: ON [%1 → %2]").arg(get3dInLabel(m_3dIn), get3dOutLabel(m_3dOut)));
    }
    emit mediaPropertiesChanged();
}

void MpvController::toggle3d() {
    set3dEnabled(!m_3dEnabled);
}

void MpvController::set3dInputFormat(const QString &inFmt) {
    m_3dIn = inFmt;
    m_3dEnabled = true;
    updateVideoFilters();
    showOsdMessage(QString("3D Source: %1").arg(get3dInLabel(inFmt)));
    emit mediaPropertiesChanged();
}

void MpvController::set3dOutputFormat(const QString &outFmt) {
    m_3dOut = outFmt;
    m_3dEnabled = true;
    updateVideoFilters();
    showOsdMessage(QString("3D Output: %1").arg(get3dOutLabel(outFmt)));
    emit mediaPropertiesChanged();
}

void MpvController::set3dSwap(bool swap) {
    m_3dSwap = swap;
    if (m_3dEnabled) {
        updateVideoFilters();
        showOsdMessage(m_3dSwap ? "3D Eyes: Right / Left (Swapped)" : "3D Eyes: Left / Right (Standard)");
    }
    emit mediaPropertiesChanged();
}

void MpvController::set3dPreset(const QString &inFmt, const QString &outFmt) {
    m_3dIn = inFmt;
    m_3dOut = outFmt;
    m_3dEnabled = true;
    updateVideoFilters();
    showOsdMessage(QString("3D Mode: ON [%1 → %2]").arg(get3dInLabel(inFmt), get3dOutLabel(outFmt)));
    emit mediaPropertiesChanged();
}

QString MpvController::get3dInLabel(const QString &fmt) {
    if (fmt == "sbs2l" || fmt == "sbs2r") return "Side by Side (Half)";
    if (fmt == "sbsl" || fmt == "sbsr") return "Side by Side (Full)";
    if (fmt == "ab2l" || fmt == "ab2r") return "Top and Bottom (Half)";
    if (fmt == "abl" || fmt == "abr") return "Top and Bottom (Full)";
    if (fmt == "irl" || fmt == "irr") return "Row Interlaced";
    if (fmt == "icl" || fmt == "icr") return "Column Interlaced";
    return fmt;
}

QString MpvController::get3dOutLabel(const QString &fmt) {
    if (fmt == "ml") return "2D Image (Left Eye)";
    if (fmt == "mr") return "2D Image (Right Eye)";
    if (fmt == "arcd") return "Red / Cyan Anaglyph (Dubois)";
    if (fmt == "arcc") return "Red / Cyan Anaglyph (Color)";
    if (fmt == "arch") return "Red / Cyan Anaglyph (Half Color)";
    if (fmt == "arcg") return "Red / Cyan Anaglyph (Monochrome)";
    if (fmt == "agmd") return "Green / Magenta Anaglyph";
    if (fmt == "aybd") return "Amber / Blue Anaglyph";
    if (fmt == "sbs2l" || fmt == "sbs2r") return "Side by Side (Half)";
    if (fmt == "sbsl" || fmt == "sbsr") return "Side by Side (Full)";
    if (fmt == "ab2l" || fmt == "ab2r") return "Top and Bottom (Half)";
    if (fmt == "abl" || fmt == "abr") return "Top and Bottom (Full)";
    if (fmt == "irl") return "Row Interlaced";
    if (fmt == "chl") return "Checkerboard";
    return fmt;
}

void MpvController::set3dMode(const QString &mode) {
    m_3dMode = mode;
    if (mode == "off") {
        set3dEnabled(false);
    } else if (mode == "sbs_2d" || mode == "sbs") {
        set3dPreset("sbs2l", "ml");
    } else if (mode == "sbs_anaglyph" || mode == "anaglyph") {
        set3dPreset("sbs2l", "arcd");
    } else if (mode == "tab_2d" || mode == "tab") {
        set3dPreset("ab2l", "ml");
    } else if (mode == "tab_anaglyph") {
        set3dPreset("ab2l", "arcd");
    } else if (mode == "sbs_full_2d") {
        set3dPreset("sbsl", "ml");
    } else if (mode == "sbs_full_anaglyph") {
        set3dPreset("sbsl", "arcd");
    } else if (mode == "tab_full_anaglyph") {
        set3dPreset("abl", "arcd");
    } else {
        set3dEnabled(false);
    }
}

QString MpvController::get3dMode() const {
    if (!m_3dEnabled) return "off";
    if (m_3dIn == "sbs2l" && m_3dOut == "ml") return "sbs_2d";
    if (m_3dIn == "sbs2l" && m_3dOut == "arcd") return "sbs_anaglyph";
    if (m_3dIn == "ab2l" && m_3dOut == "ml") return "tab_2d";
    if (m_3dIn == "ab2l" && m_3dOut == "arcd") return "tab_anaglyph";
    return m_3dIn + "_" + m_3dOut;
}

void MpvController::cycle3dMode() {
    toggle3d();
}

void MpvController::set360Vr(bool enabled) {
    m_360vr = enabled;
    m_vrYaw = 0.0;
    m_vrPitch = 0.0;
    m_vrFov = 100.0;
    updateVideoFilters();
    showOsdMessage(enabled ? "360° VR View: ON (Drag to navigate)" : "360° VR View: OFF");
}

void MpvController::adjustVrView(double deltaYaw, double deltaPitch) {
    if (!m_360vr) return;
    m_vrYaw = std::fmod(m_vrYaw + deltaYaw, 360.0);
    m_vrPitch = std::clamp(m_vrPitch + deltaPitch, -90.0, 90.0);
    updateVideoFilters();
}

void MpvController::adjustVrFov(double deltaFov) {
    if (!m_360vr) return;
    m_vrFov = std::clamp(m_vrFov + deltaFov, 30.0, 150.0);
    updateVideoFilters();
    showOsdMessage(QString("VR Field of View: %1°").arg(static_cast<int>(m_vrFov)));
}

void MpvController::clearWatchLater() {
    if (m_mpv) {
        const char *cmd[] = {"delete-watch-later-config", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::setPanAndScan(double val) {
    if (m_mpv) {
        mpv_set_property_async(m_mpv, 0, "panscan", MPV_FORMAT_DOUBLE, &val);
    }
}

void MpvController::updateVideoFilters() {
    if (!m_mpv) return;
    QStringList filters;

    if (m_vflip) filters << "vflip";
    if (m_hflip) filters << "hflip";
    if (m_deband) filters << "lavfi=[deband]";
    if (m_sharpen) filters << "lavfi=[unsharp=5:5:1.0:5:5:0.0]";
    if (m_soften) filters << "lavfi=[boxblur=1:1]";
    if (m_levelControl) filters << "lavfi=[curves=all='0/0 0.5/0.58 1/1']";
    if (m_denoise) filters << "lavfi=[hqdn3d=3:2:4:3]";
    if (m_videoTransform) filters << "lavfi=[negate]";

    if (m_360vr) {
        filters << QString("lavfi=[v360=input=equirect:output=flat:yaw=%1:pitch=%2:fov=%3]")
                       .arg(m_vrYaw, 0, 'f', 1)
                       .arg(m_vrPitch, 0, 'f', 1)
                       .arg(m_vrFov, 0, 'f', 1);
    }

    if (m_3dEnabled) {
        QString inFmt = m_3dIn;
        if (m_3dSwap) {
            if (inFmt == "sbs2l") inFmt = "sbs2r";
            else if (inFmt == "sbs2r") inFmt = "sbs2l";
            else if (inFmt == "sbsl") inFmt = "sbsr";
            else if (inFmt == "sbsr") inFmt = "sbsl";
            else if (inFmt == "ab2l") inFmt = "ab2r";
            else if (inFmt == "ab2r") inFmt = "ab2l";
            else if (inFmt == "abl") inFmt = "abr";
            else if (inFmt == "abr") inFmt = "abl";
            else if (inFmt == "irl") inFmt = "irr";
            else if (inFmt == "irr") inFmt = "irl";
            else if (inFmt == "icl") inFmt = "icr";
            else if (inFmt == "icr") inFmt = "icl";
        }
        filters << QString("lavfi=[stereo3d=%1:%2]").arg(inFmt, m_3dOut);
    }

    // Hardware decoding copy-mode switch:
    // If CPU video filters (stereo3d, curves, etc.) are active, hwdec MUST be copy mode (auto-copy)
    // so hardware decoded frames can pass into CPU lavfi filters without failure.
    if (!filters.isEmpty()) {
        if (m_hwdecConfig == "auto-safe" || m_hwdecConfig == "vaapi" || m_hwdecConfig == "nvdec" || m_hwdecConfig == "auto") {
            mpv_set_property_string(m_mpv, "hwdec", "auto-copy");
        }
    } else {
        mpv_set_property_string(m_mpv, "hwdec", m_hwdecConfig.isEmpty() ? "auto-safe" : m_hwdecConfig.toUtf8().constData());
    }

    QByteArray vfStr = filters.join(",").toUtf8();
    mpv_set_property_string(m_mpv, "vf", vfStr.constData());
}

void MpvController::toggleSoften() {
    m_soften = !m_soften;
    updateVideoFilters();
    showOsdMessage(m_soften ? "Soften Filter: ON" : "Soften Filter: OFF");
}

void MpvController::toggleLevelControl() {
    m_levelControl = !m_levelControl;
    updateVideoFilters();
    showOsdMessage(m_levelControl ? "Level Control: ON" : "Level Control: OFF");
}

void MpvController::toggleDenoise() {
    m_denoise = !m_denoise;
    updateVideoFilters();
    showOsdMessage(m_denoise ? "3D Denoise: ON" : "3D Denoise: OFF");
}

void MpvController::toggleVideoTransform() {
    m_videoTransform = !m_videoTransform;
    updateVideoFilters();
    showOsdMessage(m_videoTransform ? "Video Invert Transform: ON" : "Video Invert Transform: OFF");
}

void MpvController::adjustZoom(double delta) {
    if (m_mpv) {
        m_videoZoom = std::clamp(m_videoZoom + delta, -2.0, 3.0);
        mpv_set_property_async(m_mpv, 0, "video-zoom", MPV_FORMAT_DOUBLE, &m_videoZoom);
        showOsdMessage(QString("Zoom: %1%").arg(static_cast<int>((1.0 + m_videoZoom) * 100)));
    }
}

void MpvController::adjustPan(double dx, double dy) {
    if (m_mpv) {
        m_videoPanX += dx;
        m_videoPanY += dy;
        mpv_set_property_async(m_mpv, 0, "video-pan-x", MPV_FORMAT_DOUBLE, &m_videoPanX);
        mpv_set_property_async(m_mpv, 0, "video-pan-y", MPV_FORMAT_DOUBLE, &m_videoPanY);
        showOsdMessage(QString("Pan: X %1%, Y %2%").arg(static_cast<int>(m_videoPanX * 100)).arg(static_cast<int>(m_videoPanY * 100)));
    }
}

void MpvController::adjustScale(double sx, double sy) {
    if (m_mpv) {
        m_videoScaleX = std::clamp(m_videoScaleX + sx, 0.2, 5.0);
        m_videoScaleY = std::clamp(m_videoScaleY + sy, 0.2, 5.0);
        mpv_set_property_async(m_mpv, 0, "video-scale-x", MPV_FORMAT_DOUBLE, &m_videoScaleX);
        mpv_set_property_async(m_mpv, 0, "video-scale-y", MPV_FORMAT_DOUBLE, &m_videoScaleY);
        showOsdMessage(QString("Frame Scale: %1x x %2x").arg(m_videoScaleX, 0, 'f', 2).arg(m_videoScaleY, 0, 'f', 2));
    }
}

void MpvController::resetPanZoom() {
    m_videoZoom = 0.0;
    m_videoPanX = 0.0;
    m_videoPanY = 0.0;
    m_videoScaleX = 1.0;
    m_videoScaleY = 1.0;
    if (m_mpv) {
        mpv_set_property_async(m_mpv, 0, "video-zoom", MPV_FORMAT_DOUBLE, &m_videoZoom);
        mpv_set_property_async(m_mpv, 0, "video-pan-x", MPV_FORMAT_DOUBLE, &m_videoPanX);
        mpv_set_property_async(m_mpv, 0, "video-pan-y", MPV_FORMAT_DOUBLE, &m_videoPanY);
        mpv_set_property_async(m_mpv, 0, "video-scale-x", MPV_FORMAT_DOUBLE, &m_videoScaleX);
        mpv_set_property_async(m_mpv, 0, "video-scale-y", MPV_FORMAT_DOUBLE, &m_videoScaleY);
        showOsdMessage("Frame Size: Actual / Reset");
    }
}

void MpvController::cycleFrameSizePreset() {
    static const double presets[] = {0.0, 0.25, 0.5, -0.25};
    static int pIdx = 0;
    pIdx = (pIdx + 1) % 4;
    m_videoZoom = presets[pIdx];
    if (m_mpv) {
        mpv_set_property_async(m_mpv, 0, "video-zoom", MPV_FORMAT_DOUBLE, &m_videoZoom);
        showOsdMessage(QString("Frame Preset: %1%").arg(static_cast<int>((1.0 + m_videoZoom) * 100)));
    }
}

void MpvController::cycleFinishAction() {
    int next = (static_cast<int>(m_finishAction) + 1) % 5;
    m_finishAction = static_cast<FinishAction>(next);
    QString name = "Play Next";
    if (m_finishAction == FinishAction::RepeatFile) name = "Repeat Current File";
    else if (m_finishAction == FinishAction::RepeatPlaylist) name = "Repeat Playlist";
    else if (m_finishAction == FinishAction::Stop) name = "Stop Playback";
    else if (m_finishAction == FinishAction::Quit) name = "Quit Application";
    showOsdMessage(QString("On Playback Finished: %1").arg(name));
}

// Bookmarks & Chapters
static QString normalizeBookmarkPath(const QString &p) {
    if (p.isEmpty()) return QString();
    if (p.startsWith("http://") || p.startsWith("https://") || p.startsWith("ytdl://")) return p;
    QString canon = QFileInfo(p).canonicalFilePath();
    return canon.isEmpty() ? QFileInfo(p).absoluteFilePath() : canon;
}

void MpvController::loadBookmarks() {
    m_bookmarks.clear();
    QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QFile file(cfgDir + "/bookmarks.json");
    if (!file.open(QIODevice::ReadOnly)) return;

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) return;

    QJsonArray arr = doc.array();
    for (const auto &val : arr) {
        if (!val.isObject()) continue;
        QJsonObject obj = val.toObject();
        Bookmark bm;
        bm.time = obj.value("time").toDouble();
        bm.title = obj.value("title").toString();
        bm.filePath = obj.value("filePath").toString();
        m_bookmarks.append(bm);
    }
}

void MpvController::saveBookmarks() {
    QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(cfgDir);
    QFile file(cfgDir + "/bookmarks.json");
    if (!file.open(QIODevice::WriteOnly)) return;

    QJsonArray arr;
    for (const auto &bm : m_bookmarks) {
        QJsonObject obj;
        obj["time"] = bm.time;
        obj["title"] = bm.title;
        obj["filePath"] = bm.filePath;
        arr.append(obj);
    }
    file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

QList<Bookmark> MpvController::getBookmarksForCurrentFile() const {
    return getBookmarksForFile(m_currentFile);
}

QList<Bookmark> MpvController::getBookmarksForFile(const QString &filePath) const {
    QList<Bookmark> res;
    QString target = normalizeBookmarkPath(filePath);
    if (target.isEmpty()) return res;
    for (const auto &bm : m_bookmarks) {
        if (normalizeBookmarkPath(bm.filePath) == target) {
            res.append(bm);
        }
    }
    return res;
}

void MpvController::addBookmark(const QString &title) {
    Bookmark bm;
    bm.time = m_currentTime;
    bm.filePath = normalizeBookmarkPath(m_currentFile);
    int s = static_cast<int>(m_currentTime);
    int m = s / 60;
    int h = m / 60;
    s %= 60;
    m %= 60;
    QString timeStr = (h > 0) ? QString("%1:%2:%3").arg(h, 2, 10, QChar('0')).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'))
                             : QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    bm.title = title.isEmpty() ? QString("Bookmark @ %1").arg(timeStr) : title;
    m_bookmarks.append(bm);
    saveBookmarks();
    emit bookmarksChanged();
    showOsdMessage(QString("Added %1").arg(bm.title));
}

void MpvController::removeBookmark(int index) {
    if (index >= 0 && index < m_bookmarks.size()) {
        m_bookmarks.removeAt(index);
        saveBookmarks();
        emit bookmarksChanged();
    }
}

void MpvController::seekBookmark(int index) {
    if (index >= 0 && index < m_bookmarks.size()) {
        seek(m_bookmarks[index].time, false);
        showOsdMessage(QString("Jumped to %1").arg(m_bookmarks[index].title));
    }
}

void MpvController::exportBookmarksPbf(const QString &pbfPath) {
    QFile file(pbfPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&file);
        out << "[Bookmark]\n";
        out << "FilePath=" << m_currentFile << "\n";
        auto list = getBookmarksForCurrentFile();
        if (list.isEmpty()) list = m_bookmarks;
        for (int i = 0; i < list.size(); ++i) {
            out << QString("%1=%2*%3*\n").arg(i).arg(static_cast<int>(list[i].time * 1000)).arg(list[i].title);
        }
    }
}

void MpvController::importBookmarksPbf(const QString &pbfPath) {
    QFile file(pbfPath);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        QString fileForImport = m_currentFile;
        while (!in.atEnd()) {
            QString line = in.readLine().trimmed();
            if (line.startsWith("FilePath=", Qt::CaseInsensitive)) {
                fileForImport = line.mid(9).trimmed();
                continue;
            }
            if (line.contains("=") && line.contains("*")) {
                QString val = line.section('=', 1);
                QStringList parts = val.split('*');
                if (parts.size() >= 2) {
                    Bookmark bm;
                    bm.time = parts[0].toDouble() / 1000.0;
                    bm.title = parts[1];
                    bm.filePath = normalizeBookmarkPath(fileForImport);
                    m_bookmarks.append(bm);
                }
            }
        }
        saveBookmarks();
        emit bookmarksChanged();
    }
}

QList<ChapterInfo> MpvController::getChapters() const {
    QList<ChapterInfo> list;
    if (!m_mpv) return list;

    mpv_node node;
    if (mpv_get_property(m_mpv, "chapter-list", MPV_FORMAT_NODE, &node) >= 0) {
        if (node.format == MPV_FORMAT_NODE_ARRAY) {
            for (int i = 0; i < node.u.list->num; ++i) {
                mpv_node elem = node.u.list->values[i];
                if (elem.format == MPV_FORMAT_NODE_MAP) {
                    ChapterInfo c;
                    c.index = i;
                    for (int j = 0; j < elem.u.list->num; ++j) {
                        const char *k = elem.u.list->keys[j];
                        mpv_node val = elem.u.list->values[j];
                        if (strcmp(k, "title") == 0 && val.format == MPV_FORMAT_STRING) c.title = QString::fromUtf8(val.u.string);
                        else if (strcmp(k, "time") == 0 && val.format == MPV_FORMAT_DOUBLE) c.time = val.u.double_;
                    }
                    if (c.title.isEmpty()) c.title = QString("Chapter %1").arg(i + 1);
                    list.append(c);
                }
            }
        }
        mpv_free_node_contents(&node);
    }
    return list;
}

void MpvController::nextChapter() {
    if (m_mpv) {
        const char *cmd[] = {"add", "chapter", "1", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::prevChapter() {
    if (m_mpv) {
        const char *cmd[] = {"add", "chapter", "-1", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::seekChapter(int index) {
    if (m_mpv) {
        int64_t idx = index;
        mpv_set_property_async(m_mpv, 0, "chapter", MPV_FORMAT_INT64, &idx);
    }
}

void MpvController::setSeamlessPlayback(bool enabled) {
    if (m_mpv) {
        mpv_set_property_string(m_mpv, "gapless-audio", enabled ? "yes" : "no");
    }
}

// Devices & Recording
void MpvController::openWebcam(const QString &device) {
    loadFile(QString("av://v4l2:%1").arg(device));
}

void MpvController::openScreenCapture() {
    QScreen *scr = QGuiApplication::primaryScreen();
    int w = scr ? scr->geometry().width() : 1920;
    int h = scr ? scr->geometry().height() : 1080;
    QString disp = qgetenv("DISPLAY");
    if (disp.isEmpty()) disp = ":0.0";
    loadFile(QString("av://lavfi:x11grab?video_size=%1x%2&i=%3").arg(w).arg(h).arg(disp));
}

void MpvController::openOpticalDisc(const QString &path) {
    QString target = path;
    if (target.isEmpty() || target == "/dev/cdrom") {
        if (QFile::exists("/dev/cdrom")) target = "/dev/cdrom";
        else if (QFile::exists("/dev/dvd")) target = "/dev/dvd";
        else if (QFile::exists("/dev/sr0")) target = "/dev/sr0";
        else {
            showOsdMessage("No optical drive detected (/dev/cdrom, /dev/dvd, /dev/sr0)");
            return;
        }
    }
    loadFile(QString("dvdnav://%1").arg(target));
}

bool MpvController::startRecording(const QString &outputPath, const QString &format) {
    if (!m_mpv || m_isRecording) return false;
    m_recordOutput = outputPath;
    m_recordFormat = format.toLower();

    QFileInfo fi(outputPath);
    QDir().mkpath(fi.absolutePath());

    if (m_recordFormat == "mp4" || m_recordFormat == "gif" || m_recordFormat == "webp") {
        QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        m_recordTempFile = QString("%1/petplayer_rec_%2_%3.mkv")
                               .arg(tempDir)
                               .arg(QCoreApplication::applicationPid())
                               .arg(QDateTime::currentMSecsSinceEpoch());
        setPropertyString("stream-record", m_recordTempFile);
    } else {
        m_recordTempFile.clear();
        setPropertyString("stream-record", outputPath);
    }

    m_isRecording = true;
    emit recordingStateChanged(true);
    showOsdMessage(QString("Recording Started -> %1").arg(fi.fileName()));
    return true;
}

void MpvController::stopRecording() {
    if (!m_mpv || !m_isRecording) return;
    setPropertyString("stream-record", "");
    m_isRecording = false;
    emit recordingStateChanged(false);

    const QString outTarget = m_recordOutput;
    const QString tempFile = m_recordTempFile;
    const QString fmt = m_recordFormat;
    const QString recordedFile = (fmt == "mkv") ? outTarget : tempFile;

    // libmpv closes and flushes stream-record asynchronously after clearing the property;
    // poll until the file becomes non-empty and stops growing before finalizing or deleting.
    auto *timer = new QTimer(this);
    timer->setInterval(50);
    auto lastSize = std::make_shared<qint64>(-1);
    auto attempts = std::make_shared<int>(0);
    connect(timer, &QTimer::timeout, this, [this, timer, recordedFile, outTarget, tempFile, fmt, lastSize, attempts]() {
        ++(*attempts);
        const qint64 sz = QFile::exists(recordedFile) ? QFileInfo(recordedFile).size() : 0;
        if ((sz > 0 && sz == *lastSize) || *attempts >= 40) {
            timer->stop();
            timer->deleteLater();
            finalizeRecording(outTarget, tempFile, fmt, true);
            return;
        }
        *lastSize = sz;
    });
    timer->start();
}

void MpvController::finalizeRecording(const QString &outTarget, const QString &tempFile, const QString &fmt, bool allowTranscode) {
    if (fmt == "mkv") {
        if (QFile::exists(outTarget) && QFileInfo(outTarget).size() > 0) {
            double mb = QFileInfo(outTarget).size() / (1024.0 * 1024.0);
            showOsdMessage(QString("Recording Saved: %1 (%2 MB)").arg(QFileInfo(outTarget).fileName()).arg(mb, 0, 'f', 1));
        } else {
            showOsdMessage("Recording failed: no stream data written");
        }
        return;
    }

    if (!QFile::exists(tempFile) || QFileInfo(tempFile).size() == 0) {
        if (QFile::exists(tempFile)) QFile::remove(tempFile);
        showOsdMessage("Recording failed: no stream data captured");
        return;
    }

    QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpeg.isEmpty() || !allowTranscode) {
        QString fallbackMkv = outTarget + ".mkv";
        QFile::remove(fallbackMkv);
        if (QFile::rename(tempFile, fallbackMkv) || (QFile::copy(tempFile, fallbackMkv) && QFile::remove(tempFile))) {
            showOsdMessage(QString(ffmpeg.isEmpty() ? "ffmpeg not installed — saved raw MKV: %1"
                                                    : "Saved raw MKV on exit: %1")
                               .arg(QFileInfo(fallbackMkv).fileName()),
                           4500);
        } else {
            showOsdMessage("ffmpeg is required for MP4/GIF/WebP recording");
        }
        return;
    }

    auto *proc = new QProcess(this);
    QStringList args;
    if (fmt == "mp4") {
        args = {"-y", "-i", tempFile, "-c:v", "libx264", "-preset", "fast", "-crf", "22", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", outTarget};
    } else if (fmt == "gif") {
        args = {"-y", "-i", tempFile, "-vf", "fps=15,scale=480:-1:flags=lanczos,split[s0][s1];[s0]palettegen[p];[s1][p]paletteuse", outTarget};
    } else if (fmt == "webp") {
        args = {"-y", "-i", tempFile, "-vcodec", "libwebp", "-filter:v", "fps=15,scale=480:-1:flags=lanczos", "-lossless", "0", "-q:v", "75", "-loop", "0", "-an", outTarget};
    }

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [this, proc, tempFile, outTarget, fmt](int exitCode, QProcess::ExitStatus exitStatus) {
        QFile::remove(tempFile);
        proc->deleteLater();
        if (exitStatus == QProcess::NormalExit && exitCode == 0 && QFile::exists(outTarget) && QFileInfo(outTarget).size() > 0) {
            double mb = QFileInfo(outTarget).size() / (1024.0 * 1024.0);
            showOsdMessage(QString("Recording Saved: %1 (%2 MB)").arg(QFileInfo(outTarget).fileName()).arg(mb, 0, 'f', 1));
        } else {
            showOsdMessage(QString("Recording transcode failed (%1)").arg(fmt.toUpper()));
        }
    });

    proc->start(ffmpeg, args);
}

void MpvController::burstCapture(int count, int intervalMs, const QString &dir) {
    QString saveDir = dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : dir;
    QDir().mkpath(saveDir);
    QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    for (int i = 0; i < count; ++i) {
        QTimer::singleShot(i * intervalMs, this, [this, saveDir, ts, i]() {
            QString path = QString("%1/PetPlayer_burst_%2_%3.png")
                .arg(saveDir)
                .arg(ts)
                .arg(i + 1, 3, 10, QChar('0'));
            takeScreenshot(path);
        });
    }
    showOsdMessage(QString("Burst Capture: %1 frames").arg(count));
}

// OSD & Screenshot
void MpvController::takeScreenshot(const QString &outputPath) {
    if (m_mpv) {
        QByteArray ba = outputPath.toUtf8();
        const char *cmd[] = {"screenshot-to-file", ba.constData(), "video", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
}

void MpvController::showOsdMessage(const QString &text, int durationMs) {
    if (!m_mpv) return;
    QString durStr = QString::number(durationMs);
    QByteArray tBa = text.toUtf8();
    QByteArray dBa = durStr.toUtf8();
    const char *cmd[] = {"show-text", tBa.constData(), dBa.constData(), nullptr};
    mpv_command_async(m_mpv, 0, cmd);
}

void MpvController::toggleTabInfo() {
    if (!m_mpv) return;
    const char *cmd[] = {"script-binding", "stats/display-stats-toggle", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
}

QString MpvController::getPropertyString(const QString &prop) const {
    if (!m_mpv) return QString();
    char *val = mpv_get_property_string(m_mpv, prop.toUtf8().constData());
    if (!val) return QString();
    QString res = QString::fromUtf8(val);
    mpv_free(val);
    return res;
}

double MpvController::getPropertyDouble(const QString &prop) const {
    if (!m_mpv) return 0.0;
    double val = 0.0;
    if (mpv_get_property(m_mpv, prop.toUtf8().constData(), MPV_FORMAT_DOUBLE, &val) >= 0) {
        return val;
    }
    return 0.0;
}

int64_t MpvController::getPropertyInt(const QString &prop) const {
    if (!m_mpv) return 0;
    int64_t val = 0;
    if (mpv_get_property(m_mpv, prop.toUtf8().constData(), MPV_FORMAT_INT64, &val) >= 0) {
        return val;
    }
    return 0;
}
