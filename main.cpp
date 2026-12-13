// FPS Counter for Quest 1.40.8 - based on FPS Counter by Steven / ErisApps (MIT).
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#include "scotland2/shared/loader.hpp"
#include "paper2_scotland2/shared/logger.hpp"
#include "beatsaber-hook/shared/utils/il2cpp-functions.hpp"
#include "beatsaber-hook/shared/utils/hooking.hpp"
#include "custom-types/shared/register.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML-Lite.hpp"

#include "GlobalNamespace/VRController.hpp"
#include "HMUI/CurvedTextMeshPro.hpp"
#include "HMUI/ViewController.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"
#include "UnityEngine/XR/XRNode.hpp"
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/SceneManagement/SceneManager.hpp"

using namespace UnityEngine;

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};
static constexpr auto logger = Paper::ConstLoggerContext("FPSCounter");

// ---- config ----
static const char* cfgDir = "/sdcard/ModData/com.beatgames.beatsaber/Configs";
static const char* cfgFile = "/sdcard/ModData/com.beatgames.beatsaber/Configs/FPSCounter.txt";
static bool enabled = true, useColors = true, showInMenu = false;
static float updateRate = 0.5f, targetFps = 72, posX = 0, posY = 3.5f, posZ = 8, size = 5;
static bool dirty = true;

static void SaveCfg() {
    std::error_code ec;
    std::filesystem::create_directories(cfgDir, ec);
    std::ofstream out(cfgFile, std::ios::trunc);
    out << "enabled " << enabled << "\nuseColors " << useColors << "\nshowInMenu " << showInMenu
        << "\nupdateRate " << updateRate << "\ntargetFps " << targetFps << "\nposX " << posX
        << "\nposY " << posY << "\nposZ " << posZ << "\nsize " << size << '\n';
}
static void LoadCfg() {
    std::ifstream in(cfgFile);
    if (!in) { SaveCfg(); return; }
    std::string k; float v;
    while (in >> k >> v) {
        if (k == "enabled") enabled = v != 0;
        else if (k == "useColors") useColors = v != 0;
        else if (k == "showInMenu") showInMenu = v != 0;
        else if (k == "updateRate") updateRate = std::clamp(v, 0.1f, 5.0f);
        else if (k == "targetFps") targetFps = std::clamp(v, 30.0f, 144.0f);
        else if (k == "posX") posX = v;
        else if (k == "posY") posY = v;
        else if (k == "posZ") posZ = v;
        else if (k == "size") size = std::clamp(v, 1.0f, 40.0f);
    }
}

// ---- counter ----
static UnityW<GameObject> screenObject;
static UnityW<HMUI::CurvedTextMeshPro> text;
static float accumulated = 0, timeLeft = 0;
static int frames = 0;

static Color FpsColor(float percentage) {
    if (percentage > 0.95f) return Color(0, 1, 0, 1);
    if (percentage > 0.7f) return Color(1, 1, 0, 1);
    if (percentage > 0.5f) return Color(1, 0.64f, 0, 1);
    return Color(1, 0, 0, 1);
}

static bool Ensure() {
    if (screenObject && text) return true;
    logger.info("Creating FPS counter screen");
    auto screen = BSML::Lite::CreateFloatingScreen(Vector2(60, 30), Vector3(posX, posY, posZ), Vector3(0, 0, 0), 0.0f, false, false);
    if (!screen) { logger.error("FPS counter screen was null"); return false; }
    screenObject = screen->get_gameObject();
    Object::DontDestroyOnLoad(screenObject.ptr());
    text = BSML::Lite::CreateText(screen->get_transform(), "", 10.0f, Vector2(0, 0), Vector2(60, 30));
    text->set_alignment(TMPro::TextAlignmentOptions::Center);
    dirty = true;
    return true;
}

static void Tick() {
    std::string scene = static_cast<std::string>(SceneManagement::SceneManager::GetActiveScene().get_name());
    bool inSong = scene == "GameCore";
    bool visible = enabled && (inSong || showInMenu);
    if (screenObject && screenObject->get_activeSelf() != visible) screenObject->SetActive(visible);
    if (!visible) return;
    if (!Ensure()) return;

    if (dirty) {
        screenObject->get_transform()->set_position(Vector3(posX, posY, posZ));
        text->set_fontSize(size);
        dirty = false;
    }

    float delta = Time::get_unscaledDeltaTime();
    if (delta <= 0) return;
    accumulated += 1.0f / delta;
    timeLeft -= delta;
    frames++;
    if (timeLeft > 0) return;

    float fps = std::round(accumulated / frames);
    char buf[32];
    snprintf(buf, sizeof(buf), "FPS\n%d", (int) fps);
    text->set_text(buf);
    text->set_color(useColors ? FpsColor(fps / targetFps) : Color(1, 1, 1, 1));
    timeLeft = updateRate;
    accumulated = 0;
    frames = 0;
}

MAKE_HOOK_MATCH(ControllerUpdate, &GlobalNamespace::VRController::Update, void, GlobalNamespace::VRController* self) {
    ControllerUpdate(self);
    if (self->get_node().value__ != UnityEngine::XR::XRNode::RightHand.value__) return;
    static bool failed = false;
    if (failed) return;
    try {
        Tick();
    } catch (...) {
        failed = true;
        logger.error("FPS counter failed and was turned off for this session");
    }
}

// ---- settings ----
static void SettingsActivated(HMUI::ViewController* self, bool firstActivation, bool, bool) {
    if (!firstActivation) return;
    auto box = BSML::Lite::CreateScrollableSettingsContainer(self->get_transform());
    Transform* p = box->get_transform().ptr();

    BSML::Lite::CreateToggle(p, "FPS Counter Enabled", enabled, [](bool v) { enabled = v; SaveCfg(); });
    BSML::Lite::CreateToggle(p, "Show In Menu", showInMenu, [](bool v) { showInMenu = v; SaveCfg(); });
    BSML::Lite::CreateToggle(p, "Use FPS Colors", useColors, [](bool v) { useColors = v; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Update Rate (s)", 0.1f, updateRate, 0.1f, 5, [](float v) { updateRate = v; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Target FPS", 1.0f, targetFps, 30, 144, [](float v) { targetFps = v; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Size", 1.0f, size, 1, 40, [](float v) { size = v; dirty = true; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Position Left/Right", 0.1f, posX, -10, 10, [](float v) { posX = v; dirty = true; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Position Height", 0.1f, posY, 0, 8, [](float v) { posY = v; dirty = true; SaveCfg(); });
    BSML::Lite::CreateSliderSetting(p, "Position Distance", 0.1f, posZ, -10, 12, [](float v) { posZ = v; dirty = true; SaveCfg(); });
}

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) {
    *info = modInfo.to_c();
    Paper::Logger::RegisterFileContextId(MOD_ID);
    LoadCfg();
}

extern "C" __attribute__((visibility("default"))) void late_load() {
    il2cpp_functions::Init();
    custom_types::Register::AutoRegister();
    BSML::Init();
    BSML::Register::RegisterSettingsMenu("FPS Counter", SettingsActivated, false);
    INSTALL_HOOK(logger, ControllerUpdate);
    logger.info("FPS Counter ready");
}
