#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <stdint.h>

MYMODCFG(net.user.ps2atmosphere, PS2 Atmosphere FX, 1.0, Kamu)

// Pengaturan otomatis di configs/net.user.ps2atmosphere.cfg
ConfigEntry* cfgEnableHeatHaze       = nullptr;
ConfigEntry* cfgHeatHazeIntensity    = nullptr;
ConfigEntry* cfgHeatHazeType         = nullptr;
ConfigEntry* cfgEnableVolumetric     = nullptr;
ConfigEntry* cfgVolumetricDensity    = nullptr;
ConfigEntry* cfgEnablePS2Radiosity   = nullptr;

uintptr_t pGTASA = 0;
void* hGTASA = nullptr;

// Pointer fungsi & variabel internal PS2 di libGTASA.so
void (*HeatHazeFX)(float intensity, bool bForce) = nullptr;
void (*HeatHazeFXInit)() = nullptr;
bool* m_bHeatHazeFX = nullptr;
int* m_HeatHazeFXType = nullptr;
bool* m_bRadiosity = nullptr;

void (*VolumetricCloudsRender)() = nullptr;
void (*VolumetricCloudsInit)() = nullptr;
float* m_fVolumetricCloudDensity = nullptr;

// Variabel cuaca global (CWeather)
int16_t* OldWeatherType = nullptr;
int16_t* NewWeatherType = nullptr;
float* InterpolationValue = nullptr;

bool g_InitializedFX = false;

// Cek apakah cuaca saat ini termasuk kategori panas/terik (ID 0, 1, 2, 5, 6, 17, 18)
bool IsHotWeather(int16_t weatherId) {
    return (weatherId == 0 || weatherId == 1 || weatherId == 2 ||
            weatherId == 5 || weatherId == 6 || weatherId == 17 || weatherId == 18);
}

// Hook CPostEffects::MobileRender: menghidupkan efek gelombang panas udara (Heat Haze) saat terik
DECL_HOOKv(PostEffectsMobileRender) {
    if (!g_InitializedFX) {
        g_InitializedFX = true;
        if (HeatHazeFXInit) HeatHazeFXInit();
        if (VolumetricCloudsInit) VolumetricCloudsInit();
    }

    // Aktifkan PS2 Radiosity jika dinyalakan di .cfg
    if (m_bRadiosity && cfgEnablePS2Radiosity) {
        *m_bRadiosity = cfgEnablePS2Radiosity->GetBool();
    }

    // Jalankan PostFX Mobile standar terlebih dahulu
    PostEffectsMobileRender();

    // Suntikkan PS2 Heat Haze FX saat cuaca cerah/terik
    if (cfgEnableHeatHaze && cfgEnableHeatHaze->GetBool() && HeatHazeFX) {
        bool isHot = true;
        if (OldWeatherType && NewWeatherType) {
            isHot = IsHotWeather(*OldWeatherType) || IsHotWeather(*NewWeatherType);
        }

        if (isHot) {
            if (m_bHeatHazeFX) *m_bHeatHazeFX = true;
            if (m_HeatHazeFXType && cfgHeatHazeType) {
                *m_HeatHazeFXType = cfgHeatHazeType->GetInt();
            }
            float intensity = cfgHeatHazeIntensity ? cfgHeatHazeIntensity->GetFloat() : 1.0f;
            HeatHazeFX(intensity, true);
        } else {
            if (m_bHeatHazeFX) *m_bHeatHazeFX = false;
        }
    }
}

// Hook CClouds::Render: merender awan volumetrik berlapis khas PS2 di langit
DECL_HOOKv(CloudsRender) {
    CloudsRender();

    if (cfgEnableVolumetric && cfgEnableVolumetric->GetBool() && VolumetricCloudsRender) {
        if (m_fVolumetricCloudDensity && cfgVolumetricDensity) {
            *m_fVolumetricCloudDensity = cfgVolumetricDensity->GetFloat();
        }
        VolumetricCloudsRender();
    }
}

extern "C" void OnModLoad() {
    logger->SetTag("PS2Atmosphere");

    cfgEnableHeatHaze     = cfg->Bind("EnableHeatHaze", true, "HeatHaze");
    cfgHeatHazeIntensity  = cfg->Bind("HeatHazeIntensity", 1.0f, "HeatHaze");
    cfgHeatHazeType       = cfg->Bind("HeatHazeType", 1, "HeatHaze");
    cfgEnableVolumetric   = cfg->Bind("EnablePS2VolumetricClouds", true, "Clouds");
    cfgVolumetricDensity  = cfg->Bind("VolumetricCloudDensity", 1.0f, "Clouds");
    cfgEnablePS2Radiosity = cfg->Bind("EnablePS2Radiosity", true, "Lighting");
    cfg->Save();

    pGTASA = aml->GetLib("libGTASA.so");
    hGTASA = aml->GetLibHandle("libGTASA.so");
    if (!pGTASA || !hGTASA) return;

    // Simbol Heat Haze & Radiosity (terkonfirmasi 100% dari libGTASA.so kamu)
    SET_TO(HeatHazeFX,               aml->GetSym(hGTASA, "_ZN12CPostEffects10HeatHazeFXEfb"));
    SET_TO(HeatHazeFXInit,           aml->GetSym(hGTASA, "_ZN12CPostEffects14HeatHazeFXInitEv"));
    SET_TO(m_bHeatHazeFX,            aml->GetSym(hGTASA, "_ZN12CPostEffects13m_bHeatHazeFXE"));
    SET_TO(m_HeatHazeFXType,         aml->GetSym(hGTASA, "_ZN12CPostEffects16m_HeatHazeFXTypeE"));
    SET_TO(m_bRadiosity,             aml->GetSym(hGTASA, "_ZN12CPostEffects12m_bRadiosityE"));

    // Simbol Awan Original PS2 (terkonfirmasi 100% dari libGTASA.so kamu)
    SET_TO(VolumetricCloudsRender,   aml->GetSym(hGTASA, "_ZN7CClouds22VolumetricCloudsRenderEv"));
    SET_TO(VolumetricCloudsInit,     aml->GetSym(hGTASA, "_ZN7CClouds20VolumetricCloudsInitEv"));
    SET_TO(m_fVolumetricCloudDensity,aml->GetSym(hGTASA, "_ZN7CClouds25m_fVolumetricCloudDensityE"));

    // Simbol Cuaca (opsional jika tersedia)
    SET_TO(OldWeatherType,           aml->GetSym(hGTASA, "_ZN8CWeather14OldWeatherTypeE"));
    SET_TO(NewWeatherType,           aml->GetSym(hGTASA, "_ZN8CWeather14NewWeatherTypeE"));

    uintptr_t symMobileRender = aml->GetSym(hGTASA, "_ZN12CPostEffects12MobileRenderEv");
    uintptr_t symCloudsRender = aml->GetSym(hGTASA, "_ZN7CClouds6RenderEv");

    if (symMobileRender) HOOK(PostEffectsMobileRender, symMobileRender);
    if (symCloudsRender) HOOK(CloudsRender, symCloudsRender);
}
