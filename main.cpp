#include <Geode/Geode.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <fstream>
#include <sstream>
#include <vector>

using namespace geode::prelude;

struct MacroEvent {
    int frame;
    int button;
    bool down;
    bool p1;
};

namespace State {
    std::vector<MacroEvent> macro;
    bool recording = false;
    bool playing = false;
    bool replaying = false;
    size_t cursor = 0;
    int frame = 0;
    float speeds[4] = {0.5f, 1.f, 2.f, 4.f};
    const char* speedNames[4] = {"0.5", "1", "2", "4"};
    int speedIndex = 1;
    bool fakeClick = true;
}

static void notify(const std::string& text) {
    Notification::create(text, NotificationIcon::Info)->show();
}

static void applySpeed() {
    CCDirector::get()->getScheduler()->setTimeScale(State::speeds[State::speedIndex]);
}

static void spawnFakeClick(CCNode* parent, CCPoint pos) {
    auto dot = CCDrawNode::create();
    dot->drawDot(ccp(0, 0), 18.f, ccc4f(1.f, 1.f, 1.f, 0.8f));
    dot->setPosition(pos);
    dot->setZOrder(9999);
    parent->addChild(dot);
    dot->runAction(CCSequence::create(
        CCScaleTo::create(0.25f, 1.8f),
        CCRemoveSelf::create(),
        nullptr
    ));
}

// ---------- Простой разбор JSON для .ebm и .gdr.json ----------
// Оба формата содержат объекты с полями frame, btn, down, 2p.
static bool readNumber(const std::string& seg, const std::string& key, long long& out) {
    auto pos = seg.find("\"" + key + "\"");
    if (pos == std::string::npos) return false;
    pos = seg.find(':', pos);
    if (pos == std::string::npos) return false;
    out = std::stoll(seg.substr(pos + 1));
    return true;
}

static bool readBool(const std::string& seg, const std::string& key, bool& out) {
    auto pos = seg.find("\"" + key + "\"");
    if (pos == std::string::npos) return false;
    pos = seg.find(':', pos);
    if (pos == std::string::npos) return false;
    out = seg.find("true", pos) != std::string::npos &&
          seg.find("true", pos) < seg.find_first_of(",}", pos);
    return true;
}

static std::vector<MacroEvent> parseMacro(const std::string& text) {
    std::vector<MacroEvent> result;
    std::stringstream ss(text);
    std::string seg;
    while (std::getline(ss, seg, '{')) {
        long long frame = 0, btn = 0;
        bool down = false, twoP = false;
        if (!readNumber(seg, "frame", frame)) continue;
        readNumber(seg, "btn", btn);
        readBool(seg, "down", down);
        readBool(seg, "2p", twoP);
        result.push_back({(int)frame, (int)btn, down, !twoP});
    }
    return result;
}

static std::string readFile(const std::filesystem::path& p) {
    std::ifstream f(p);
    std::stringstream buf;
    buf << f.rdbuf();
    return buf.str();
}

static void writeEbm(const std::filesystem::path& p) {
    std::ofstream f(p);
    f << "{\n  \"format\": \"ebm\",\n  \"version\": 1,\n  \"framerate\": 240,\n  \"inputs\": [\n";
    for (size_t i = 0; i < State::macro.size(); i++) {
        auto& e = State::macro[i];
        f << "    {\"frame\": " << e.frame << ", \"btn\": " << e.button
          << ", \"down\": " << (e.down ? "true" : "false")
          << ", \"2p\": " << (e.p1 ? "false" : "true") << "}"
          << (i + 1 < State::macro.size() ? ",\n" : "\n");
    }
    f << "  ]\n}\n";
}

static void writeGdrJson(const std::filesystem::path& p) {
    std::ofstream f(p);
    f << "{\n  \"author\": \"easyBot\",\n  \"description\": \"Converted macro\",\n"
      << "  \"gameVersion\": 2.2081,\n  \"version\": 1.0,\n  \"framerate\": 240.0,\n"
      << "  \"seed\": 0,\n  \"coins\": 0,\n  \"ldm\": false,\n"
      << "  \"bot\": {\"name\": \"easyBot\", \"version\": \"v2.0.0\"},\n"
      << "  \"inputs\": [\n";
    for (size_t i = 0; i < State::macro.size(); i++) {
        auto& e = State::macro[i];
        f << "    {\"2p\": " << (e.p1 ? "false" : "true")
          << ", \"btn\": " << e.button
          << ", \"down\": " << (e.down ? "true" : "false")
          << ", \"frame\": " << e.frame << "}"
          << (i + 1 < State::macro.size() ? ",\n" : "\n");
    }
    f << "  ],\n  \"frameFixes\": []\n}\n";
}

// Записываем нажатия и показываем fake click
class $modify(EBGameLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (State::recording && !State::replaying) {
            State::macro.push_back({State::frame, button, down, isPlayer1});
        }
        if (State::fakeClick && down) {
            auto player = isPlayer1 ? this->m_player1 : this->m_player2;
            if (player) {
                spawnFakeClick(this, player->getPosition());
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

// Воспроизведение и скорость
class $modify(EBPlayLayer, PlayLayer) {
    void update(float dt) {
        if (State::playing || State::recording) {
            State::frame++;
        }
        if (State::playing) {
            applySpeed();
            while (State::cursor < State::macro.size() &&
                   State::macro[State::cursor].frame <= State::frame) {
                auto& e = State::macro[State::cursor];
                State::replaying = true;
                if (e.down) {
                    this->pushButton(e.button, e.p1);
                } else {
                    this->releaseButton(e.button, e.p1);
                }
                State::replaying = false;
                State::cursor++;
            }
            if (State::cursor >= State::macro.size()) {
                State::playing = false;
                CCDirector::get()->getScheduler()->setTimeScale(1.f);
                notify("Макрос закончился");
            }
        } else {
            CCDirector::get()->getScheduler()->setTimeScale(1.f);
        }
        PlayLayer::update(dt);
    }

    void resetLevel() {
        if (State::recording) {
            State::macro.clear();
        }
        State::frame = 0;
        State::cursor = 0;
        PlayLayer::resetLevel();
    }
};

// Меню в паузе
class $modify(EBPauseLayer, PauseLayer) {
    struct Fields {
        CCLayerColor* panel = nullptr;
    };

    void customSetup() {
        PauseLayer::customSetup();
        auto winSize = CCDirector::get()->getWinSize();

        auto toggleMenu = CCMenu::create();
        auto toggleSprite = CCSprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
        auto toggleBtn = CCMenuItemSpriteExtra::create(
            toggleSprite, this, menu_selector(EBPauseLayer::onToggle)
        );
        toggleMenu->addChild(toggleBtn);
        toggleMenu->setPosition(winSize.width - 35.f, 35.f);
        this->addChild(toggleMenu, 100);

        auto panel = CCLayerColor::create(ccc4(0, 0, 0, 170), 230, 230);
        panel->setPosition(ccp(winSize.width / 2 - 115, winSize.height / 2 - 115));
        panel->setVisible(false);
        this->addChild(panel, 101);
        m_fields->panel = panel;

        auto menu = CCMenu::create();
        menu->addChild(makeButton("Record", menu_selector(EBPauseLayer::onRecord)));
        menu->addChild(makeButton("Play", menu_selector(EBPauseLayer::onPlay)));
        menu->addChild(makeButton("Save", menu_selector(EBPauseLayer::onSave)));
        menu->addChild(makeButton("Load", menu_selector(EBPauseLayer::onLoad)));
        menu->addChild(makeButton("Speed", menu_selector(EBPauseLayer::onSpeed)));
        menu->addChild(makeButton("Fake click", menu_selector(EBPauseLayer::onFakeClick)));
        menu->alignItemsVerticallyWithPadding(6.f);
        menu->setPosition(ccp(115, 115));
        panel->addChild(menu);
    }

    CCMenuItemSpriteExtra* makeButton(const char* text, SEL_MenuHandler sel) {
        auto spr = ButtonSprite::create(text);
        return CCMenuItemSpriteExtra::create(spr, this, sel);
    }

    void onToggle(CCObject*) {
        m_fields->panel->setVisible(!m_fields->panel->isVisible());
    }

    void onRecord(CCObject*) {
        if (State::recording) {
            State::recording = false;
            notify("Запись остановлена: " + std::to_string(State::macro.size()) + " событий");
        } else {
            State::macro.clear();
            State::frame = 0;
            State::cursor = 0;
            State::playing = false;
            State::recording = true;
            notify("Запись начата");
        }
    }

    void onPlay(CCObject*) {
        if (State::macro.empty()) {
            notify("Макрос пустой");
            return;
        }
        State::recording = false;
        State::playing = true;
        State::frame = 0;
        State::cursor = 0;
        notify("Воспроизведение");
        this->onResume(nullptr);
    }

    void onSave(CCObject*) {
        auto dir = Mod::get()->getSaveDir();
        writeEbm(dir / "macro.ebm");
        writeGdrJson(dir / "macro.gdr.json");
        notify("Сохранено: macro.ebm и macro.gdr.json (" +
               std::to_string(State::macro.size()) + " событий)");
    }

    void onLoad(CCObject*) {
        auto dir = Mod::get()->getSaveDir();
        std::filesystem::path path;
        if (std::filesystem::exists(dir / "import.gdr.json")) {
            path = dir / "import.gdr.json";
        } else if (std::filesystem::exists(dir / "macro.ebm")) {
            path = dir / "macro.ebm";
        } else {
            notify("Положите import.gdr.json или macro.ebm в папку мода");
            return;
        }
        State::macro = parseMacro(readFile(path));
        if (State::macro.empty()) {
            notify("В файле нет нажатий");
            return;
        }
        notify("Загружено: " + std::to_string(State::macro.size()) + " событий");
    }

    void onSpeed(CCObject*) {
        State::speedIndex = (State::speedIndex + 1) % 4;
        notify(std::string("Скорость x") + State::speedNames[State::speedIndex]);
    }

    void onFakeClick(CCObject*) {
        State::fakeClick = !State::fakeClick;
        notify(State::fakeClick ? "Fake click включён" : "Fake click выключен");
    }
};
