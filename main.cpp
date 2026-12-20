#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <math.h>
#include <stdint.h>
#include <time.h>

MYMODCFG(net.user.ps2atmosphere, PS2 Atmosphere FX, 1.2, Kamu)

ConfigEntry* cfgEnableHeatShimmer  = nullptr;
ConfigEntry* cfgHeatShimmerStrength= nullptr;
ConfigEntry* cfgEnablePS2Clouds    = nullptr;
ConfigEntry* cfgEnablePS2Color     = nullptr;
ConfigEntry* cfgWarmthIntensity    = nullptr;

uintptr_t pGTASA = 0;
void* hGTASA = nullptr;

// Struktur warna RGBA RenderWare
struct RwRGBA {
    uint8_t r, g, b, a;
};

// Pointer fungsi internal GTA SA
void (*ColourFilter)(RwRGBA c1, RwRGBA c2) = nullptr;
bool* m_bRadiosity = nullptr;

void (*MovingFogInit)() = nullptr;
void (*MovingFogUpdate)() = nullptr;
void (*MovingFogRender)() = nullptr;
float* m_fFrothIntensity = nullptr;

int16_t* OldWeatherType = nullptr;
int16_t* NewWeatherType = nullptr;
float* TheCamera_FOV = nullptr;

bool g_Initialized = false;
float g_HeatPhase = 0.0f;

bool IsHotWeather(int16_t w) {
    return (w == 0 || w == 1 || w == 2 || w == 5 || w == 6 || w == 17 || w == 18);
}

DECL_HOOKv(PostEffectsMobileRender) {
    if (!g_Initialized) {
        g_Initialized = true;
        if (MovingFogInit) MovingFogInit();
    }

    bool isHot = true;
    if (OldWeatherType && NewWeatherType) {
        isHot = IsHotWeather(*OldWeatherType) || IsHotWeather(*NewWeatherType);
    }

    // Aktifkan PS2 Radiosity (pencahayaan hangat PS2)
    if (m_bRadiosity && cfgEnablePS2Color) {
        *m_bRadiosity = cfgEnablePS2Color->GetBool();
    }

    PostEffectsMobileRender();

    // 1. Efek panas terik PS2 yang bersih (tanpa kotak-kotak HeatHazeFX yang rusak!)
    if (isHot) {
        // Filter warna jingga/emas halus khas terik matahari PS2 (SkyGfx style)
        if (cfgEnablePS2Color && cfgEnablePS2Color->GetBool() && ColourFilter) {
            int strength = cfgWarmthIntensity ? cfgWarmthIntensity->GetInt() : 28;
            if (strength > 80) strength = 80;
            if (strength > 0) {
                RwRGBA topCol    = { 255, 195, 110, (uint8_t)strength };
                RwRGBA bottomCol = { 255, 165, 80,  (uint8_t)(strength / 2) };
                ColourFilter(topCol, bottomCol);
            }
        }

        // Efek fatamorgana / getaran gelombang udara panas halus pada FOV kamera
        if (cfgEnableHeatShimmer && cfgEnableHeatShimmer->GetBool() && TheCamera_FOV) {
            g_HeatPhase += 0.22f;
            float amp = cfgHeatShimmerStrength ? cfgHeatShimmerStrength->GetFloat() : 0.18f;
            *TheCamera_FOV += sinf(g_HeatPhase) * amp;
        }
    }
}

DECL_HOOKv(CloudsRender) {
    CloudsRender();

    // Update & Render lapisan awan bergerak original PS2 di langit
    if (cfgEnablePS2Clouds && cfgEnablePS2Clouds->GetBool()) {
        if (m_fFrothIntensity) *m_fFrothIntensity = 1.0f;
        if (MovingFogUpdate) MovingFogUpdate();
        if (MovingFogRender) MovingFogRender();
    }
}

extern "C" void OnModLoad() {
    logger->SetTag("PS2Atmosphere");

    cfgEnableHeatShimmer   = cfg->Bind("EnableHeatShimmer", true, "HeatFX");
    cfgHeatShimmerStrength = cfg->Bind("HeatShimmerStrength", 0.18f, "HeatFX");
    cfgEnablePS2Color      = cfg->Bind("EnablePS2WarmColorFilter", true, "Lighting");
    cfgWarmthIntensity     = cfg->Bind("WarmthFilterAlpha", 28, "Lighting");
    cfgEnablePS2Clouds     = cfg->Bind("EnablePS2Clouds", true, "Clouds");
    cfg->Save();

    pGTASA = aml->GetLib("libGTASA.so");
    hGTASA = aml->GetLibHandle("libGTASA.so");
    if (!pGTASA || !hGTASA) return;

    SET_TO(ColourFilter,      aml->GetSym(hGTASA, "_ZN12CPostEffects12ColourFilterE6RwRGBAS0_"));
    SET_TO(m_bRadiosity,      aml->GetSym(hGTASA, "_ZN12CPostEffects12m_bRadiosityE"));

    SET_TO(MovingFogInit,     aml->GetSym(hGTASA, "_ZN7CClouds13MovingFogInitEv"));
    SET_TO(MovingFogUpdate,   aml->GetSym(hGTASA, "_ZN7CClouds16MovingFog_UpdateEv"));
    SET_TO(MovingFogRender,   aml->GetSym(hGTASA, "_ZN7CClouds15MovingFogRenderEv"));
    SET_TO(m_fFrothIntensity, aml->GetSym(hGTASA, "_ZN7CClouds17m_fFrothIntensityE"));

    SET_TO(OldWeatherType,    aml->GetSym(hGTASA, "_ZN8CWeather14OldWeatherTypeE"));
    SET_TO(NewWeatherType,    aml->GetSym(hGTASA, "_ZN8CWeather14NewWeatherTypeE"));

    // Pointer TheCamera + offset FOV (0xD4 pada CCamera di 32-bit Android)
    uintptr_t addrCamera = aml->GetSym(hGTASA, "TheCamera");
    if (addrCamera) {
        TheCamera_FOV = (float*)(addrCamera + 0xD4);
    }

    uintptr_t symMobileRender = aml->GetSym(hGTASA, "_ZN12CPostEffects12MobileRenderEv");
    uintptr_t symCloudsRender = aml->GetSym(hGTASA, "_ZN7CClouds6RenderEv");

    if (symMobileRender) HOOK(PostEffectsMobileRender, symMobileRender);
    if (symCloudsRender) HOOK(CloudsRender, symCloudsRender);
}
