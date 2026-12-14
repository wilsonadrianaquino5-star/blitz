#pragma once
#include <Geode/Geode.hpp>
#include <matjson.hpp>
#include <algorithm>
#include <string>
#include <vector>

using namespace geode::prelude;

// Un "rango" = todas las runs que empiezan en el mismo % (un startpos).
// Se supera cuando la run llega al siguiente startpos (o al 100%).
struct RangeStats {
    int startPercent = 0;
    int attempts = 0;
    int passes = 0;
    int firstPassAttempts = 0; // intentos que hicieron falta para el primer pase
    float bestEnd = 0.f;
    double playtime = 0.0;     // segundos
};

struct Profile {
    int levelID = 0;
    std::string name;
    std::vector<RangeStats> ranges; // siempre ordenados por startPercent

    // % que hay que alcanzar para superar el rango que empieza en startPercent
    int targetOf(int startPercent) const {
        for (auto const& r : ranges) {
            if (r.startPercent > startPercent) return r.startPercent;
        }
        return 100;
    }
};

struct RunResult {
    bool passed = false;
    bool firstPass = false;
    int to = 100;
};

inline std::string fmtTime(double seconds) {
    int t = static_cast<int>(seconds);
    if (t >= 3600) return fmt::format("{}h{:02}m", t / 3600, (t % 3600) / 60);
    return fmt::format("{}m{:02}s", t / 60, t % 60);
}

class Store {
public:
    static Store& get() {
        static Store instance;
        return instance;
    }

    static bool sameLevel(Profile const& p, int levelID, std::string const& name) {
        if (p.levelID != levelID) return false;
        return levelID != 0 || p.name == name; // niveles locales (id 0) se distinguen por nombre
    }

    Profile* findProfile(int levelID, std::string const& name) {
        for (auto& p : m_profiles) {
            if (sameLevel(p, levelID, name)) return &p;
        }
        return nullptr;
    }

    RangeStats* findRange(int levelID, std::string const& name, int startPercent) {
        auto* p = this->findProfile(levelID, name);
        if (!p) return nullptr;
        for (auto& r : p->ranges) {
            if (r.startPercent == startPercent) return &r;
        }
        return nullptr;
    }

    void removeProfile(int levelID, std::string const& name) {
        m_profiles.erase(
            std::remove_if(m_profiles.begin(), m_profiles.end(),
                [&](Profile const& p) { return sameLevel(p, levelID, name); }),
            m_profiles.end()
        );
    }

    RunResult record(
        int levelID, std::string const& name,
        int startPercent, float endPercent, double seconds, bool completed
    ) {
        auto* profile = this->findProfile(levelID, name);
        if (!profile) {
            Profile p;
            p.levelID = levelID;
            p.name = name;
            m_profiles.push_back(std::move(p));
            profile = &m_profiles.back();
        }

        bool exists = false;
        for (auto const& r : profile->ranges) {
            if (r.startPercent == startPercent) exists = true;
        }
        if (!exists) {
            RangeStats r;
            r.startPercent = startPercent;
            profile->ranges.push_back(r);
            std::sort(profile->ranges.begin(), profile->ranges.end(),
                [](RangeStats const& a, RangeStats const& b) {
                    return a.startPercent < b.startPercent;
                });
        }

        RunResult result;
        result.to = profile->targetOf(startPercent);
        result.passed = completed || endPercent >= static_cast<float>(result.to);

        for (auto& r : profile->ranges) {
            if (r.startPercent != startPercent) continue;
            r.attempts += 1;
            r.playtime += seconds;
            r.bestEnd = std::max(r.bestEnd, endPercent);
            if (result.passed) {
                if (r.passes == 0) {
                    r.firstPassAttempts = r.attempts;
                    result.firstPass = true;
                }
                r.passes += 1;
            }
            break;
        }
        return result;
    }

    // ---------- Informes (texto con colores de GD) ----------

    static std::string shownName(Profile const& p, bool streamer) {
        if (!streamer || p.name.empty()) return p.name.empty() ? "Nivel sin nombre" : p.name;
        return p.name.substr(0, 1) + "***";
    }

    std::string report(Profile const& p, bool streamer) const {
        int attempts = 0, done = 0;
        double time = 0.0;
        for (auto const& r : p.ranges) {
            attempts += r.attempts;
            time += r.playtime;
            if (r.passes > 0) done += 1;
        }

        std::string out = fmt::format("<cy>{}</c>\n", shownName(p, streamer));
        out += fmt::format(
            "Rangos superados: {}/{}  |  Intentos: {}  |  Tiempo: {}\n\n",
            done, p.ranges.size(), attempts, fmtTime(time)
        );

        for (auto const& r : p.ranges) {
            bool ok = r.passes > 0;
            out += fmt::format(
                "{} {}% -> {}%  |  int. {}  |  mejor {:.0f}%  |  pases {}{}  |  {}\n",
                ok ? "<cg>[OK]</c>" : "[  ]",
                r.startPercent, p.targetOf(r.startPercent),
                r.attempts, r.bestEnd, r.passes,
                ok ? fmt::format(" (1ro en {})", r.firstPassAttempts) : std::string(),
                fmtTime(r.playtime)
            );
        }
        if (p.ranges.empty()) out += "Todavia no hay runs registradas.\n";
        return out;
    }

    std::string graph(Profile const& p, bool streamer) const {
        int maxA = 1;
        double maxT = 1.0;
        for (auto const& r : p.ranges) {
            maxA = std::max(maxA, r.attempts);
            maxT = std::max(maxT, r.playtime);
        }

        std::string out = fmt::format("<cy>{}</c>\n\n<cl>Intentos por rango</c>\n", shownName(p, streamer));
        for (auto const& r : p.ranges) {
            int n = r.attempts * 24 / maxA;
            out += fmt::format("{:>3}%  {}  {}\n", r.startPercent, std::string(n, '|'), r.attempts);
        }
        out += "\n<cl>Tiempo por rango</c>\n";
        for (auto const& r : p.ranges) {
            int n = static_cast<int>(r.playtime * 24.0 / maxT);
            out += fmt::format("{:>3}%  {}  {}\n", r.startPercent, std::string(n, '|'), fmtTime(r.playtime));
        }
        if (p.ranges.empty()) out += "\nSin datos todavia.\n";
        return out;
    }

    // ---------- Persistencia ----------

    std::string toJsonString() const {
        auto root = matjson::Value::array();
        for (auto const& p : m_profiles) {
            auto pv = matjson::Value::object();
            pv["levelID"] = p.levelID;
            pv["name"] = p.name;

            auto rv = matjson::Value::array();
            for (auto const& r : p.ranges) {
                auto o = matjson::Value::object();
                o["start"] = r.startPercent;
                o["attempts"] = r.attempts;
                o["passes"] = r.passes;
                o["first"] = r.firstPassAttempts;
                o["best"] = static_cast<double>(r.bestEnd);
                o["time"] = r.playtime;
                rv.push(o);
            }
            pv["ranges"] = rv;
            root.push(pv);
        }
        return root.dump();
    }

    bool fromJsonString(std::string const& raw) {
        auto parsed = matjson::parse(raw);
        if (parsed.isErr()) return false;

        auto root = parsed.unwrap();
        if (!root.isArray()) return false;

        std::vector<Profile> loaded;
        for (size_t i = 0; i < root.size(); ++i) {
            auto pv = root[i];
            Profile p;
            p.levelID = static_cast<int>(pv["levelID"].asInt().unwrapOr(0));
            p.name = pv["name"].asString().unwrapOr(std::string());

            auto rv = pv["ranges"];
            for (size_t j = 0; j < rv.size(); ++j) {
                auto r = rv[j];
                RangeStats s;
                s.startPercent = static_cast<int>(r["start"].asInt().unwrapOr(0));
                s.attempts = static_cast<int>(r["attempts"].asInt().unwrapOr(0));
                s.passes = static_cast<int>(r["passes"].asInt().unwrapOr(0));
                s.firstPassAttempts = static_cast<int>(r["first"].asInt().unwrapOr(0));
                s.bestEnd = static_cast<float>(r["best"].asDouble().unwrapOr(0.0));
                s.playtime = r["time"].asDouble().unwrapOr(0.0);
                p.ranges.push_back(s);
            }
            std::sort(p.ranges.begin(), p.ranges.end(),
                [](RangeStats const& a, RangeStats const& b) {
                    return a.startPercent < b.startPercent;
                });
            loaded.push_back(std::move(p));
        }
        m_profiles = std::move(loaded);
        return true;
    }

    void load() {
        this->fromJsonString(Mod::get()->getSavedValue<std::string>("profiles", "[]"));
    }

    void save() {
        Mod::get()->setSavedValue<std::string>("profiles", this->toJsonString());
    }

private:
    std::vector<Profile> m_profiles;
};
