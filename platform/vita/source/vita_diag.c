/* Vita start-up information and live status for minishcap-log.txt. */
#include "tmc_diag.h"
#include "tmc_platform.h"
#include "port_runtime_config.h"

#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <psp2/rtc.h>

#include <stdio.h>
#include <string.h>

extern bool Port_Config_VitaFullView(void);
extern int Port_Config_Get3DSDisplayStyle(void);
extern bool Port_Config_VitaRearTouch(void);

const char* TmcDiag_MemoryText(void) {
    static char buf[64];
    SceKernelFreeMemorySizeInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (sceKernelGetFreeMemorySize(&info) < 0) return "?";
    snprintf(buf, sizeof(buf), "user %dK cdram %dK", info.size_user / 1024, info.size_cdram / 1024);
    return buf;
}

void TmcDiag_LogSystemInfo(void) {
    SceKernelSystemSwVersion sw;
    memset(&sw, 0, sizeof(sw));
    sw.size = sizeof(sw);
    sceKernelGetSystemSwVersion(&sw);
    const int model = sceKernelGetModel();
    SceDateTime now;
    memset(&now, 0, sizeof(now));
    sceRtcGetCurrentClockLocalTime(&now);
    TmcDiag_Logf("[sys] started %04d-%02d-%02d %02d:%02d:%02d\n", now.year, now.month, now.day, now.hour,
                 now.minute, now.second);
    TmcDiag_Logf("[sys] build=%s %s fw=%s model=0x%x (%s)\n", __DATE__, __TIME__, sw.versionString, model,
                 model == 0x20000 ? "PS TV" : "Vita");
    TmcDiag_Logf("[sys] clock cpu=%dMHz bus=%dMHz gpu=%dMHz xbar=%dMHz\n", scePowerGetArmClockFrequency(),
                 scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
                 scePowerGetGpuXbarClockFrequency());
    TmcDiag_Logf("[sys] battery=%d%% volt=%dmV charging=%d external=%d low=%d temp=%.1fC remaining=%dmin\n",
                 scePowerGetBatteryLifePercent(), scePowerGetBatteryVolt(), (int)scePowerIsBatteryCharging(), (int)scePowerIsPowerOnline(),
                 (int)scePowerIsLowBattery(), scePowerGetBatteryTemp() / 100.0, scePowerGetBatteryLifeTime());
    TmcDiag_Logf("[sys] free memory: %s\n", TmcDiag_MemoryText());
}

int TmcDiag_BatteryPercent(void) {
    static int sPercent = -1;
    static uint64_t sNextUs;
    const uint64_t now = TmcSys_TimeUs();
    if (now >= sNextUs) {
        sPercent = scePowerGetBatteryLifePercent();
        sNextUs = now + 2000000u;
    }
    return sPercent;
}

const char* TmcDiag_PlatformText(void) {
    static char buf[96];
    snprintf(buf, sizeof(buf), "battery=%d%%%s temp=%.1fC cpu=%dMHz", scePowerGetBatteryLifePercent(),
             scePowerIsBatteryCharging() ? "+" : "", scePowerGetBatteryTemp() / 100.0,
             scePowerGetArmClockFrequency());
    return buf;
}

void TmcDiag_LogSettings(void) {
    /* Without a saved reborn_mask the built-in defaults apply (they are only
     * written to the ini after the first toggle). */
    extern unsigned Port_Reborn_GetMask(void);
    const int hasReborn = Port_Config_HasRebornMask();
    TmcDiag_Logf("[cfg] style=%d wide=%d fullview=%d colorfix=%d volume=%.2f rear_touch=%d turbo=%u reborn=0x%x%s\n",
                 Port_Config_Get3DSDisplayStyle(), (int)Port_Config_WidescreenEnabled(),
                 (int)Port_Config_VitaFullView(), (int)Port_Config_GetColorCorrection(),
                 (double)Port_Config_GetMasterVolume(), (int)Port_Config_VitaRearTouch(),
                 Port_Config_GetTurboMultiplier(), hasReborn ? Port_Config_GetRebornMask() : Port_Reborn_GetMask(),
                 hasReborn ? "" : " (default)");
}
