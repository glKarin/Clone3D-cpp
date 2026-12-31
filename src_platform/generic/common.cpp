#include "common.h"

#include <filesystem>
#include <fstream>

#include "platform_sys.h"
#include "argh/argh.h"
#include "json.h"

#define C3D_NAME "Clone3D-cpp"
#define C3D_VERSION (1 << 24 | 0 << 16 | 0 << 8 | 0)
#define C3D_MAGIC ('C' << 24 | '3' << 16 | 'D' << 8 | 'C')

namespace c3d
{
Cvar g_windowWidth("r_windowWidth", "960", CVAR_ARCHIVE | CVAR_INIT);
Cvar g_windowHeight("r_windowHeight", "544", CVAR_ARCHIVE | CVAR_INIT);
Cvar g_windowPosX("r_windowPosX", "-1", CVAR_ARCHIVE | CVAR_INIT);
Cvar g_windowPosY("r_windowPosY", "-1", CVAR_ARCHIVE | CVAR_INIT);
#ifdef _BUILD_SERVER
Cvar g_runServer("com_runServer", "0", CVAR_ARCHIVE);
#endif
Cvar g_serverPort("si_serverPort", "7777", CVAR_ARCHIVE);
};

namespace
{
    std::string Com_GetString(const argh::parser &parser, const char *name, const char *defValue)
    {
        std::string result;
        parser(std::string("-") + name, defValue) >> result;
        return result;
    }

    int Com_GetInt(const argh::parser &parser, const char *name, int defValue)
    {
        parser(std::string("-") + name, defValue) >> defValue;
        return defValue;
    }

    float Com_GetFloat(const argh::parser &parser, const char *name, float defValue)
    {
        parser(std::string("-") + name, defValue) >> defValue;
        return defValue;
    }

    bool Com_GetBool(const argh::parser &parser, const char *name, bool defValue)
    {
        if (parser[std::string("-") + name])
            return true;
        return defValue;
    }

    inline std::string Com_GetSettingFilePath()
    {
        std::filesystem::path path{"data/Clone3D"};
        path /= "settings.json";
        return path.string();
    }

    void Com_ReadSettings()
    {
        c3d::Json json;
        if (!json.Open(Com_GetSettingFilePath().c_str()))
            return;

        auto meta = json.Read("meta");
        if (!meta)
        {
            platform::log("Can't read meta from settings file");
            return;
        }
        json.SetCurrent(meta);
        std::string str;
        if (!json.ReadString("name", str))
        {
            platform::log("Can't read name from settings file");
        }
        unsigned int u;
        if (!json.ReadUnsignedInt("magic", u))
        {
            platform::log("Can't read magic from settings file");
            return;
        }
        if (u != C3D_MAGIC)
        {
            platform::log("magic number mismatch: %u != %u", u, C3D_MAGIC);
            return;
        }
        if (!json.ReadUnsignedInt("version", u))
        {
            platform::log("Can't read version from settings file");
            u = 0;
        }
        if (u != C3D_VERSION)
        {
            platform::log("version number mismatch: %u != %u", u, C3D_VERSION);
            return;
        }
        json.SetCurrent();

        auto list = c3d::cvarSystem->GetCvars(c3d::CVAR_ARCHIVE, c3d::CVAR_READONLY);
        for (auto &cvar : list)
        {
            if (json.ReadAsString(cvar.GetName(), str))
                cvar.SetString(str.c_str());
        }
    }

    void Com_WriteSettings()
    {
        c3d::Json json;
        json.NewObject();

        auto meta = json.NewObject();
        json.WriteString("name", C3D_NAME);
        json.WriteUnsignedInt("magic", C3D_MAGIC);
        json.WriteUnsignedInt("version", C3D_VERSION);
        json.SetCurrent();
        json.Write("meta", meta);

        auto list = c3d::cvarSystem->GetCvars(c3d::CVAR_ARCHIVE);
        std::string str;
        for (auto &cvar : list)
        {
            json.WriteString(cvar.GetName(), cvar.GetString());
        }

        json.Save(Com_GetSettingFilePath().c_str());
    }
};

void c3d::Com_Init(int argc, char *argv[])
{
    Com_ReadSettings();

    argh::parser cmdLine;
    cmdLine.parse(argc, argv, argh::parser::PREFER_PARAM_FOR_UNREG_OPTION);

    auto &&list = cvarSystem->GetCvars(0, CVAR_READONLY);
    std::string str;
    for (auto &cvar : list)
    {
        str = Com_GetString(cmdLine, cvar.GetName(), cvar.GetString());
        if (!str.empty())
            cvar.SetString(str.c_str());
    }

    cvarSystem->AddFlags(CVAR_READONLY, CVAR_INIT, CVAR_READONLY);

    platform::log("Window position=%dx%d", g_windowPosX.GetInteger(), g_windowPosY.GetInteger());
    platform::log("Window size=%dx%d", g_windowWidth.GetInteger(), g_windowHeight.GetInteger());
}

void c3d::Com_Shutdown()
{
    Com_WriteSettings();
}
