#include <Geode/Geode.hpp>
#include <Geode/loader/ModEvent.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <chrono>
#include <functional>
#include "Store.hpp"

using namespace geode::prelude;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

$on_mod(Loaded) {
    Store::get().load();
    log::info("[PracticeTracker] cargado");
}

$on_mod(DataSaved) {
    Store::get().save();
}

// ---------- Utilidades ----------

static bool setting(char const* key) {
    return Mod::get()->getSettingValue<bool>(key);
}

static void toast(std::string const& text, NotificationIcon icon = NotificationIcon::Success) {
    Notification::create(text, icon)->show();
}

static std::string levelName(GJGameLevel* level) {
    return std::string(level->m_levelName.c_str());
}

// % de inicio de la run actual (para la etiqueta del menu de pausa)
static int g_currentStart = 0;

// ---------- PlayLayer: detecta las runs ----------

class $modify(TrackerPlayLayer, PlayLayer) {
    struct Fields {
        int startPercent = 0;
        bool runOpen = false;
        double runTime = 0.0;   // tiempo de juego (segun el juego)
        double realTime = 0.0;  // tiempo real medido con el reloj del sistema
        Clock::time_point last = Clock::now();
    };

    bool trackable() {
        if (!m_level) return false;
        if (m_isPracticeMode && setting("ignore-practice")) return false;
        return true;
    }

    int levelID() { return m_level->m_levelID.value(); }

    // Si el tiempo del juego no coincide con el reloj real, hay speedhack
    bool speedLooksFake() {
        if (!setting("detect-speedhack")) return false;
        if (m_fields->realTime < 3.0) return false; // muy corto para juzgar
        double ratio = m_fields->runTime / m_fields->realTime;
        return ratio < 0.8 || ratio > 1.25;
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (!this->trackable()) {
            m_fields->runOpen = false;
            return;
        }
        // Tras el reset, el jugador esta en el startpos (o en 0%)
        m_fields->startPercent = static_cast<int>(this->getCurrentPercent());
        m_fields->runOpen = true;
        m_fields->runTime = 0.0;
        m_fields->realTime = 0.0;
        m_fields->last = Clock::now();
        g_currentStart = m_fields->startPercent;
        log::info("[PracticeTracker] run iniciada en {}%", m_fields->startPercent);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto now = Clock::now();
        double real = std::chrono::duration<double>(now - m_fields->last).count();
        m_fields->last = now;

        // Fotogramas muy largos = pausa o lag: no cuentan
        if (!m_fields->runOpen || real >= 0.25) return;
        if (m_player1 && !m_player1->m_isDead) {
            m_fields->runTime += dt;
            m_fields->realTime += real;
        }
    }

    void finishRun(float endPercent, bool completed) {
        m_fields->runOpen = false;
        log::info("[PracticeTracker] run terminada en {:.1f}% (inicio {}%)", endPercent, m_fields->startPercent);

        if (this->speedLooksFake()) {
            log::warn("Run ignorada: velocidad del juego anormal");
            toast("Run ignorada (velocidad anormal)", NotificationIcon::Warning);
            return;
        }

        auto result = Store::get().record(
            this->levelID(), levelName(m_level),
            m_fields->startPercent, endPercent,
            m_fields->runTime, completed
        );

        if (result.passed) {
            if (setting("notify-pass")) {
                toast(fmt::format("Rango {}% -> {}% superado!", m_fields->startPercent, result.to));
            }
            if (setting("play-sound")) {
                FMODAudioEngine::sharedEngine()->playEffect("achievement_01.ogg");
            }
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* obj) {
        bool wasOpen = m_fields->runOpen;
        PlayLayer::destroyPlayer(player, obj);

        if (!wasOpen) return;
        if (obj == m_anticheatSpike) return;  // el pincho anti-cheat no cuenta
        if (!m_player1->m_isDead) return;     // noclip: no murio de verdad

        this->finishRun(this->getCurrentPercent(), false);
    }

    void levelComplete() {
        bool wasOpen = m_fields->runOpen;
        PlayLayer::levelComplete();
        if (wasOpen) this->finishRun(100.f, true);
    }

    void onQuit() {
        PlayLayer::onQuit();
        auto saved = Mod::get()->saveData(); // guardar al salir del nivel
        (void)saved;
    }
};

// ---------- Menu de pausa: botones ----------

static Profile* currentProfile() {
    auto pl = PlayLayer::get();
    if (!pl || !pl->m_level) return nullptr;
    return Store::get().findProfile(pl->m_level->m_levelID.value(), levelName(pl->m_level));
}

static void showText(char const* title, std::string const& text) {
    FLAlertLayer::create(nullptr, title, text.c_str(), "Cerrar", nullptr, 460.f, true, 280.f, 1.f)->show();
}

static void onStats() {
    auto p = currentProfile();
    if (!p) return toast("Todavia no hay datos de este nivel", NotificationIcon::Warning);
    showText("Estadisticas", Store::get().report(*p, setting("streamer-mode")));
}

static void onGraph() {
    auto p = currentProfile();
    if (!p) return toast("Todavia no hay datos de este nivel", NotificationIcon::Warning);
    showText("Grafico", Store::get().graph(*p, setting("streamer-mode")));
}

static void onExport() {
    auto path = Mod::get()->getSaveDir() / "backup.json";
    auto res = file::writeString(path, Store::get().toJsonString());
    if (res.isOk()) {
        toast("Copia guardada en la carpeta de datos del mod (backup.json)");
    } else {
        toast("No se pudo guardar la copia", NotificationIcon::Error);
    }
}

static void onImport() {
    auto path = Mod::get()->getSaveDir() / "backup.json";
    auto res = file::readString(path);
    if (res.isErr()) return toast("No hay backup.json para importar", NotificationIcon::Warning);
    if (!Store::get().fromJsonString(res.unwrap())) {
        return toast("El archivo backup.json no es valido", NotificationIcon::Error);
    }
    Store::get().save();
    toast("Datos importados");
}

static void onDelete() {
    // Hay que pulsar dos veces en menos de 5 segundos para confirmar
    static Clock::time_point armed{};
    auto pl = PlayLayer::get();
    if (!pl || !pl->m_level) return;

    auto now = Clock::now();
    if (armed != Clock::time_point{} && now - armed < 5s) {
        armed = Clock::time_point{};
        Store::get().removeProfile(pl->m_level->m_levelID.value(), levelName(pl->m_level));
        toast("Datos de este nivel borrados");
    } else {
        armed = now;
        toast("Pulsa Borrar otra vez (5 s) para confirmar", NotificationIcon::Warning);
    }
}

class $modify(TrackerPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        log::info("[PracticeTracker] menu de pausa listo");

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});

        float y = 160.f;
        auto add = [&](char const* label, std::function<void()> fn) {
            auto spr = ButtonSprite::create(label);
            spr->setScale(0.55f);
            auto item = CCMenuItemExt::createSpriteExtra(spr, [fn](CCMenuItemSpriteExtra*) { fn(); });
            item->setPosition({55.f, y});
            menu->addChild(item);
            y -= 30.f;
        };
        add("Stats", onStats);
        add("Grafico", onGraph);
        add("Exportar", onExport);
        add("Importar", onImport);
        add("Borrar", onDelete);
        this->addChild(menu);

        // Resumen del rango actual, abajo en el centro
        auto pl = PlayLayer::get();
        if (!pl || !pl->m_level) return;
        auto* r = Store::get().findRange(
            pl->m_level->m_levelID.value(), levelName(pl->m_level), g_currentStart
        );
        std::string text = r
            ? fmt::format(
                "Inicio {}% | Intentos {} | Mejor {:.0f}% | Pases {} | {}",
                r->startPercent, r->attempts, r->bestEnd, r->passes, fmtTime(r->playtime)
            )
            : fmt::format("Inicio {}% | sin datos todavia", g_currentStart);

        auto size = CCDirector::get()->getWinSize();
        auto label = CCLabelBMFont::create(text.c_str(), "bigFont.fnt");
        label->setScale(0.4f);
        label->setPosition({size.width / 2, 18.f});
        this->addChild(label);
    }
};
