#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    struct RunSegment {
        int start;
        int end;
    };

    std::string getLevelKey(GJGameLevel* level) {
        if (!level) {
            return "runcounter_unknown";
        }

        const int id = level->m_levelID.value();
        if (id > 0) {
            return fmt::format("runcounter_runs_id_{}", id);
        }

        return fmt::format(
            "runcounter_runs_local_{}",
            std::string(level->m_levelName)
        );
    }

    std::map<int, int> loadBestRuns(GJGameLevel* level) {
        std::map<int, int> bestByStart;
        if (!level) {
            return bestByStart;
        }

        const auto raw =
            Mod::get()->getSavedValue<std::string>(getLevelKey(level));

        if (raw.empty()) {
            return bestByStart;
        }

        std::stringstream stream(raw);
        std::string item;

        while (std::getline(stream, item, ';')) {
            const auto dash = item.find('-');
            if (dash == std::string::npos) {
                continue;
            }

            const int start =
                numFromString<int>(item.substr(0, dash)).unwrapOr(-1);
            const int end =
                numFromString<int>(item.substr(dash + 1)).unwrapOr(-1);

            if (start >= 0 && start < 100 && end > start && end <= 100) {
                auto& bestEnd = bestByStart[start];
                bestEnd = std::max(bestEnd, end);
            }
        }

        return bestByStart;
    }

    void saveRun(GJGameLevel* level, int startPct, int endPct) {
        if (!level || level->isPlatformer()) {
            return;
        }

        startPct = std::clamp(startPct, 0, 99);
        endPct = std::clamp(endPct, 0, 100);

        if (endPct <= startPct) {
            return;
        }

        auto bestByStart = loadBestRuns(level);
        const auto it = bestByStart.find(startPct);

        if (it != bestByStart.end() && endPct <= it->second) {
            return;
        }

        bestByStart[startPct] = endPct;

        std::string serialized;
        for (const auto& [start, end] : bestByStart) {
            if (!serialized.empty()) {
                serialized += ';';
            }
            serialized += fmt::format("{}-{}", start, end);
        }

        Mod::get()->setSavedValue<std::string>(
            getLevelKey(level),
            serialized
        );
    }

    void resetRuns(GJGameLevel* level) {
        if (!level) {
            return;
        }

        Mod::get()->setSavedValue<std::string>(getLevelKey(level), "");
    }

    std::string buildRunReport(GJGameLevel* level) {
        const auto bestByStart = loadBestRuns(level);

        if (bestByStart.empty()) {
            return
                "Пока нет записанных ранов на этом уровне.\n"
                "Поиграйте с 0% или со StartPos, и мод запишет результаты!";
        }

        std::vector<RunSegment> runs;
        runs.reserve(bestByStart.size());

        for (const auto& [start, end] : bestByStart) {
            runs.push_back({start, end});
        }

        // Greedy interval coverage: at each point choose the run that
        // reaches furthest while starting at or before the current point.
        int current = 0;
        std::vector<RunSegment> chosen;
        std::vector<RunSegment> gaps;

        while (current < 100) {
            int bestIndex = -1;
            int bestEnd = current;

            for (int i = 0; i < static_cast<int>(runs.size()); ++i) {
                if (runs[i].start <= current && runs[i].end > bestEnd) {
                    bestEnd = runs[i].end;
                    bestIndex = i;
                }
            }

            if (bestIndex >= 0) {
                chosen.push_back(runs[bestIndex]);
                current = bestEnd;
                continue;
            }

            int nextStart = 100;
            for (const auto& run : runs) {
                if (run.start > current && run.start < nextStart) {
                    nextStart = run.start;
                }
            }

            // nextStart is always greater than current, so this loop advances.
            gaps.push_back({current, nextStart});
            current = nextStart;
        }

        std::string chain;
        for (size_t i = 0; i < chosen.size(); ++i) {
            if (i > 0) {
                chain += ", ";
            }
            chain += fmt::format(
                "{}-{}%",
                chosen[i].start,
                chosen[i].end
            );
        }

        if (gaps.empty()) {
            const auto count = chosen.size();
            const char* word =
                count == 1 ? "ран" :
                (count % 100 >= 2 && count % 100 <= 4) ? "рана" :
                "ранов";

            return fmt::format(
                "Есть цепочка ранов, закрывающая 0-100%!\n\n"
                "<cy>Количество ранов:</c> {} {}\n"
                "<cy>Цепочка:</c>\n{}",
                count,
                word,
                chain
            );
        }

        std::string gapText;
        for (size_t i = 0; i < gaps.size(); ++i) {
            if (i > 0) {
                gapText += ", ";
            }
            gapText += fmt::format(
                "{}-{}%",
                gaps[i].start,
                gaps[i].end
            );
        }

        return fmt::format(
            "<cr>Покрытие 0-100% пока не собрано.</c>\n"
            "<cy>Незакрытые участки:</c> {}\n\n"
            "<cy>Найденная цепочка ({} ранов):</c>\n{}",
            gapText,
            chosen.size(),
            chain.empty() ? "нет" : chain
        );
    }
}

class $modify(RunCounterPlayLayer, PlayLayer) {
    struct Fields {
        // A fresh level starts at 0%; resetLevel/loadFromCheckpoint update
        // this value when the player restarts or loads a checkpoint.
        int m_startPercent = 0;
    };

    void resetLevel() {
        PlayLayer::resetLevel();
        m_fields->m_startPercent = this->getCurrentPercentInt();
    }

    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        PlayLayer::loadFromCheckpoint(checkpoint);
        m_fields->m_startPercent = this->getCurrentPercentInt();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        const bool wasDead = m_player1 && m_player1->m_isDead;

        PlayLayer::destroyPlayer(player, object);

        if (!wasDead && m_player1 && m_player1->m_isDead) {
            saveRun(
                m_level,
                m_fields->m_startPercent,
                this->getCurrentPercentInt()
            );
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        saveRun(m_level, m_fields->m_startPercent, 100);
    }
};

class $modify(RunCounterLevelInfoLayer, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) {
            return false;
        }

        // Place the counter button beside the favorite button when present.
        if (auto favoriteButton = this->getChildByIDRecursive("favorite-button")) {
            if (auto menu = favoriteButton->getParent()) {
                auto sprite = CircleButtonSprite::createWithSpriteFrameName(
                    "GJ_timeIcon_001.png",
                    1.f,
                    CircleBaseColor::Green,
                    CircleBaseSize::Small
                );

                auto button = CCMenuItemSpriteExtra::create(
                    sprite,
                    this,
                    menu_selector(RunCounterLevelInfoLayer::onRunCounterBtn)
                );

                button->setID("run-counter-button"_spr);
                button->setPosition(
                    favoriteButton->getPosition() + CCPoint{42.f, 0.f}
                );
                menu->addChild(button);
            }
        }

        return true;
    }

    void onRunCounterBtn(CCObject*) {
        Ref<GJGameLevel> level = m_level;

        geode::createQuickPopup(
            "Счётчик ранов",
            buildRunReport(level),
            "Сбросить",
            "ОК",
            [level](auto*, bool secondButton) {
                // The left button is "Сбросить"; the right button is "ОК".
                if (!secondButton) {
                    geode::createQuickPopup(
                        "Сброс ранов",
                        "Точно удалить все записанные раны для этого уровня?",
                        "Отмена",
                        "Удалить",
                        [level](auto*, bool confirmed) {
                            if (confirmed) {
                                resetRuns(level);
                                Notification::create(
                                    "Раны сброшены!",
                                    NotificationIcon::Success
                                )->show();
                            }
                        }
                    );
                }
            }
        );
    }
};
