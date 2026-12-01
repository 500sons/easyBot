#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace geode::prelude;

class $modify(EasyBotMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        log::info("easyBot loaded on Geometry Dash 2.2081!");

        auto myButton = CCMenuItemSpriteExtra::create(
            CCSprite::createWithSpriteFrameName("GJ_likeBtn_001.png"),
            this,
            menu_selector(EasyBotMenuLayer::onEasyBotButton)
        );

        auto menu = this->getChildByID("bottom-menu");
        if (menu) {
            menu->addChild(myButton);
            myButton->setID("easybot-btn"_spr);
            menu->updateLayout();
        }

        return true;
    }

    void onEasyBotButton(CCObject*) {
        FLAlertLayer::create(
            "easyBot",
            "easyBot v1.0.0 успешно загружен для GD 2.2081!",
            "ОК"
        )->show();
    }
};
