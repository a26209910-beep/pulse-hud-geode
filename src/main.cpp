#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

using namespace geode::prelude;

namespace {
    using Clock = std::chrono::steady_clock;

    struct LevelSession {
        int attempts = 0;
        double bestPercent = 0.0;
        int peakCps = 0;
        int deaths = 0;
        bool completed = false;
    };

    // Session stats persist for the lifetime of the app session, keyed per level.
    std::unordered_map<std::string, LevelSession> g_sessions;

    std::string makeLevelKey(GJGameLevel* level) {
        if (!level) return "unknown";
        int id = level->m_levelID.value();
        if (id > 0) {
            return fmt::format("id:{}", id);
        }
        return fmt::format("local:{}:{}", std::string(level->m_levelName), level->m_levelLength.value());
    }

    LevelSession& getSession(GJGameLevel* level) {
        return g_sessions[makeLevelKey(level)];
    }

    std::string formatTimer(double seconds) {
        if (seconds < 0.0) seconds = 0.0;
        int mins = static_cast<int>(seconds) / 60;
        double rem = seconds - mins * 60.0;
        return fmt::format("{:02d}:{:04.1f}", mins, rem);
    }

    class PulseHUDNode : public cocos2d::CCNode {
    public:
        static PulseHUDNode* create(PlayLayer* playLayer) {
            auto ret = new (std::nothrow) PulseHUDNode();
            if (ret && ret->init(playLayer)) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        bool init(PlayLayer* playLayer) {
            if (!CCNode::init()) return false;
            m_playLayer = playLayer;
            m_attemptStart = Clock::now();

            this->setID("pulse-hud-overlay"_spr);
            this->setAnchorPoint({0.0f, 0.0f});

            // Background card
            m_bg = cocos2d::CCLayerColor::create({12, 14, 22, 165}, 128.0f, 44.0f);
            m_bg->ignoreAnchorPointForPosition(false);
            m_bg->setAnchorPoint({0.5f, 0.5f});
            this->addChild(m_bg, 0);

            // Accent bar on left side
            m_accent = cocos2d::CCLayerColor::create({80, 210, 255, 230}, 2.5f, 44.0f);
            m_accent->ignoreAnchorPointForPosition(false);
            m_accent->setAnchorPoint({0.0f, 0.5f});
            this->addChild(m_accent, 1);

            // Text labels (chatFont.fnt is crisp and legible on mobile screens)
            m_cpsLabel = cocos2d::CCLabelBMFont::create("CPS 0 (max 0)", "chatFont.fnt");
            m_timerLabel = cocos2d::CCLabelBMFont::create("Time 00:00.0", "chatFont.fnt");
            m_sessionLabel = cocos2d::CCLabelBMFont::create("Att 1 | Best 0%", "chatFont.fnt");

            for (auto* lbl : {m_cpsLabel, m_timerLabel, m_sessionLabel}) {
                lbl->setAnchorPoint({0.0f, 0.5f});
                lbl->setScale(0.56f);
                this->addChild(lbl, 2);
            }

            m_cpsLabel->setColor({235, 245, 255});
            m_timerLabel->setColor({205, 218, 235});
            m_sessionLabel->setColor({195, 235, 210});

            this->applyLayout();
            this->scheduleUpdate();
            return true;
        }

        void onTap() {
            auto now = Clock::now();
            m_taps.push_back(now);
            pruneTaps(now);

            int currentCps = static_cast<int>(m_taps.size());
            if (m_playLayer && m_playLayer->m_level) {
                auto& session = getSession(m_playLayer->m_level);
                if (currentCps > session.peakCps) {
                    session.peakCps = currentCps;
                }
            }

            if (Mod::get()->getSettingValue<bool>("pulse-on-tap") &&
                Mod::get()->getSettingValue<bool>("enabled")) {
                float baseScale = static_cast<float>(Mod::get()->getSettingValue<double>("scale"));
                this->stopActionByTag(0x9015);
                auto* seq = cocos2d::CCSequence::create(
                    cocos2d::CCScaleTo::create(0.045f, baseScale * 1.07f),
                    cocos2d::CCScaleTo::create(0.09f, baseScale),
                    nullptr
                );
                seq->setTag(0x9015);
                this->runAction(seq);
            }
        }

        void onAttemptReset() {
            m_attemptStart = Clock::now();
            m_beatBestThisAttempt = false;
            m_taps.clear();
            this->applyLayout();
        }

        void onPlayerDeath() {
            if (!m_playLayer || !m_playLayer->m_level) return;
            auto& session = getSession(m_playLayer->m_level);
            session.deaths++;
            double pct = getCurrentPercent();
            if (pct > session.bestPercent) {
                session.bestPercent = pct;
            }
        }

        void onLevelComplete() {
            if (!m_playLayer || !m_playLayer->m_level) return;
            auto& session = getSession(m_playLayer->m_level);
            session.bestPercent = 100.0;
            session.completed = true;
            m_beatBestThisAttempt = true;
        }

        void update(float /*dt*/) override {
            auto* mod = Mod::get();
            bool enabled = mod->getSettingValue<bool>("enabled");
            this->setVisible(enabled);
            if (!enabled || !m_playLayer) return;

            bool showCps = mod->getSettingValue<bool>("show-cps");
            bool showTimer = mod->getSettingValue<bool>("show-timer");
            bool showSession = mod->getSettingValue<bool>("show-session-best");

            // Avoid updating layout every frame unless settings actually changed.
            int64_t opacityPct = mod->getSettingValue<int64_t>("opacity");
            double scaleVal = mod->getSettingValue<double>("scale");
            std::string corner = mod->getSettingValue<std::string>("corner");
            if (showCps != m_lastShowCps ||
                showTimer != m_lastShowTimer ||
                showSession != m_lastShowSession ||
                opacityPct != m_lastOpacity ||
                std::abs(scaleVal - m_lastScale) > 0.001 ||
                corner != m_lastCorner) {
                this->applyLayout();
            }

            auto now = Clock::now();
            pruneTaps(now);

            auto& session = getSession(m_playLayer->m_level);
            int cps = static_cast<int>(m_taps.size());

            if (showCps) {
                m_cpsLabel->setString(fmt::format("CPS {} (max {})", cps, session.peakCps).c_str());
            }

            if (showTimer) {
                double elapsed = std::chrono::duration<double>(now - m_attemptStart).count();
                m_timerLabel->setString(fmt::format("Time {}", formatTimer(elapsed)).c_str());
            }

            if (showSession) {
                double currentPct = getCurrentPercent();
                if (!m_playLayer->m_isPracticeMode && currentPct > session.bestPercent) {
                    session.bestPercent = currentPct;
                    m_beatBestThisAttempt = true;
                }

                int shownBest = static_cast<int>(std::floor(session.bestPercent + 0.0001));
                m_sessionLabel->setString(
                    fmt::format("Att {} | Best {}%", session.attempts, shownBest).c_str()
                );

                if (m_beatBestThisAttempt) {
                    m_sessionLabel->setColor({110, 255, 145});
                    m_accent->setColor({110, 255, 145});
                } else {
                    m_sessionLabel->setColor({195, 235, 210});
                    m_accent->setColor({80, 210, 255});
                }
            }
        }

    private:
        PlayLayer* m_playLayer = nullptr;
        cocos2d::CCLayerColor* m_bg = nullptr;
        cocos2d::CCLayerColor* m_accent = nullptr;
        cocos2d::CCLabelBMFont* m_cpsLabel = nullptr;
        cocos2d::CCLabelBMFont* m_timerLabel = nullptr;
        cocos2d::CCLabelBMFont* m_sessionLabel = nullptr;

        std::deque<Clock::time_point> m_taps;
        Clock::time_point m_attemptStart;
        bool m_beatBestThisAttempt = false;

        // Cached layout state to skip unnecessary repositioning
        bool m_lastShowCps = true;
        bool m_lastShowTimer = true;
        bool m_lastShowSession = true;
        int64_t m_lastOpacity = 85;
        double m_lastScale = 0.9;
        std::string m_lastCorner = "top-left";

        void pruneTaps(Clock::time_point now) {
            constexpr auto kWindow = std::chrono::seconds(1);
            while (!m_taps.empty() && (now - m_taps.front()) > kWindow) {
                m_taps.pop_front();
            }
        }

        double getCurrentPercent() const {
            if (!m_playLayer) return 0.0;
            return std::clamp(static_cast<double>(m_playLayer->getCurrentPercent()), 0.0, 100.0);
        }

        void applyLayout() {
            auto* mod = Mod::get();
            bool showCps = mod->getSettingValue<bool>("show-cps");
            bool showTimer = mod->getSettingValue<bool>("show-timer");
            bool showSession = mod->getSettingValue<bool>("show-session-best");
            int64_t opacityPct = std::clamp<int64_t>(mod->getSettingValue<int64_t>("opacity"), 30, 100);
            float scale = static_cast<float>(std::clamp(mod->getSettingValue<double>("scale"), 0.5, 1.5));
            std::string corner = mod->getSettingValue<std::string>("corner");

            m_lastShowCps = showCps;
            m_lastShowTimer = showTimer;
            m_lastShowSession = showSession;
            m_lastOpacity = opacityPct;
            m_lastScale = scale;
            m_lastCorner = corner;

            m_cpsLabel->setVisible(showCps);
            m_timerLabel->setVisible(showTimer);
            m_sessionLabel->setVisible(showSession);

            std::vector<cocos2d::CCLabelBMFont*> active;
            if (showCps) active.push_back(m_cpsLabel);
            if (showTimer) active.push_back(m_timerLabel);
            if (showSession) active.push_back(m_sessionLabel);

            if (active.empty()) {
                m_bg->setVisible(false);
                m_accent->setVisible(false);
                return;
            }
            m_bg->setVisible(true);
            m_accent->setVisible(true);

            constexpr float kWidth = 116.0f;
            constexpr float kRowHeight = 13.0f;
            constexpr float kPadY = 6.0f;
            float height = static_cast<float>(active.size()) * kRowHeight + kPadY * 2.0f;

            m_bg->setContentSize({kWidth, height});
            m_accent->setContentSize({2.5f, height});
            m_accent->setPosition({-kWidth * 0.5f, 0.0f});

            GLubyte bgAlpha = static_cast<GLubyte>(opacityPct * 185 / 100);
            GLubyte textAlpha = static_cast<GLubyte>(opacityPct * 255 / 100);
            m_bg->setOpacity(bgAlpha);
            m_accent->setOpacity(textAlpha);

            float startY = height * 0.5f - kPadY - kRowHeight * 0.5f;
            for (size_t i = 0; i < active.size(); ++i) {
                active[i]->setPosition({-kWidth * 0.5f + 8.0f, startY - static_cast<float>(i) * kRowHeight});
                active[i]->setOpacity(textAlpha);
            }

            this->setContentSize({kWidth, height});
            this->setScale(scale);

            auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
            constexpr float kMarginX = 12.0f;
            constexpr float kMarginY = 12.0f;
            float halfW = kWidth * 0.5f * scale;
            float halfH = height * 0.5f * scale;

            float x = kMarginX + halfW;
            float y = winSize.height - kMarginY - halfH;

            if (corner == "top-right") {
                x = winSize.width - kMarginX - halfW;
                y = winSize.height - kMarginY - halfH;
            } else if (corner == "bottom-left") {
                x = kMarginX + halfW;
                y = kMarginY + halfH;
            } else if (corner == "bottom-right") {
                x = winSize.width - kMarginX - halfW;
                y = kMarginY + halfH;
            }

            this->setPosition({x, y});
        }
    };
} // namespace

class $modify(PulseGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
        if (!down) return;

        if (auto* pl = PlayLayer::get()) {
            if (static_cast<GJBaseGameLayer*>(pl) == this) {
                if (auto* hud = static_cast<PulseHUDNode*>(pl->getChildByID("pulse-hud-overlay"_spr))) {
                    hud->onTap();
                }
            }
        }
    }
};

class $modify(PulsePlayLayer, PlayLayer) {
    struct Fields {
        PulseHUDNode* m_hud = nullptr;
        bool m_countedInitialAttempt = false;
    };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) {
            return false;
        }

        auto* hud = PulseHUDNode::create(this);
        if (hud) {
            this->addChild(hud, 150);
            m_fields->m_hud = hud;
        }

        // Count first attempt on level entry.
        if (level && !m_fields->m_countedInitialAttempt) {
            getSession(level).attempts++;
            m_fields->m_countedInitialAttempt = true;
        }

        return true;
    }

    void resetLevel() {
        PlayLayer::resetLevel();

        if (m_level && m_fields->m_countedInitialAttempt) {
            getSession(m_level).attempts++;
        }
        if (m_fields->m_hud) {
            m_fields->m_hud->onAttemptReset();
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool wasDead = m_player1 && m_player1->m_isDead;
        PlayLayer::destroyPlayer(player, object);
        bool isNowDead = m_player1 && m_player1->m_isDead;

        if (!wasDead && isNowDead && m_fields->m_hud) {
            m_fields->m_hud->onPlayerDeath();
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (m_fields->m_hud) {
            m_fields->m_hud->onLevelComplete();
        }
    }

    void onQuit() {
        m_fields->m_hud = nullptr;
        PlayLayer::onQuit();
    }
};

class $modify(PulsePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto* pl = PlayLayer::get();
        if (!pl || !pl->m_level) return;

        const auto& session = getSession(pl->m_level);
        int bestPct = static_cast<int>(std::floor(session.bestPercent + 0.0001));

        auto text = fmt::format(
            "Session: {} att  |  Best: {}%  |  Peak: {} CPS  |  Deaths: {}",
            session.attempts,
            bestPct,
            session.peakCps,
            session.deaths
        );

        auto* label = cocos2d::CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
        label->setID("pulse-hud-pause-summary"_spr);
        label->setScale(0.68f);
        label->setColor(session.completed ? cocos2d::ccColor3B{110, 255, 145} : cocos2d::ccColor3B{210, 225, 245});

        auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        label->setPosition({winSize.width * 0.5f, 22.0f});
        this->addChild(label, 20);
    }
};
