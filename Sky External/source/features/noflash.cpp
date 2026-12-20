#include "noflash.h"
#include "frame.h"
#include "../globals/globals.h"
#include "../offsets/offsets.h"
#include <cmath>

namespace features
{
    namespace
    {
        struct FlashBackup
        {
            bool valid = false;
            std::uintptr_t pawn = 0;
            float bangTime = 0.0f;
            float duration = 0.0f;
            float overlayAlpha = 0.0f;
            float maxAlpha = 0.0f;
            ULONGLONG suppressStart = 0;
        };

        FlashBackup flashBackup;
    }

    void NoFlash::Run(const Memory& memory) noexcept
    {
        if (!globals::NoFlashEnabled)
        {
            Restore(memory);
            return;
        }
        if (!frame.valid || !frame.localAlive || !frame.localPawn || !offsets::flFlashDuration)
            return;
        if (flashBackup.valid && flashBackup.pawn != frame.localPawn)
            Restore(memory);

        const bool flashing = std::isfinite(frame.flash) && frame.flash > 0.0f && frame.flash <= 30.0f;
        if (!flashing)
        {
            if (flashBackup.valid)
            {
                const double elapsed = static_cast<double>(GetTickCount64() - flashBackup.suppressStart) / 1000.0;
                if (flashBackup.duration <= 0.0f || elapsed >= static_cast<double>(flashBackup.duration))
                    flashBackup = {};
            }
            return;
        }

        const std::uintptr_t pawn = frame.localPawn;
        if (!flashBackup.valid)
        {
            flashBackup = {};
            flashBackup.pawn = pawn;
            flashBackup.suppressStart = GetTickCount64();
            if (offsets::m_flFlashBangTime)
                memory.TryRead<float>(pawn + offsets::m_flFlashBangTime, flashBackup.bangTime);
            memory.TryRead<float>(pawn + offsets::flFlashDuration, flashBackup.duration);
            if (offsets::m_flFlashOverlayAlpha)
                memory.TryRead<float>(pawn + offsets::m_flFlashOverlayAlpha, flashBackup.overlayAlpha);
            if (offsets::m_flFlashMaxAlpha)
                memory.TryRead<float>(pawn + offsets::m_flFlashMaxAlpha, flashBackup.maxAlpha);
            if (!(flashBackup.duration > 0.0f) || flashBackup.duration > 30.0f)
                flashBackup.duration = frame.flash;
            flashBackup.valid = true;
        }

        memory.Write<float>(pawn + offsets::flFlashDuration, 0.0f);
        if (offsets::m_flFlashOverlayAlpha)
            memory.Write<float>(pawn + offsets::m_flFlashOverlayAlpha, 0.0f);
        frame.flash = 0.0f;
    }

    void NoFlash::Restore(const Memory& memory) noexcept
    {
        if (!flashBackup.valid)
            return;
        const FlashBackup backup = flashBackup;
        flashBackup = {};
        if (!backup.pawn || !offsets::flFlashDuration)
            return;
        const double elapsed = static_cast<double>(GetTickCount64() - backup.suppressStart) / 1000.0;
        const float remaining = backup.duration - static_cast<float>(elapsed);
        if (remaining > 0.02f)
        {
            if (offsets::m_flFlashBangTime)
                memory.Write<float>(backup.pawn + offsets::m_flFlashBangTime, backup.bangTime);
            memory.Write<float>(backup.pawn + offsets::flFlashDuration, remaining);
            if (offsets::m_flFlashOverlayAlpha)
            {
                float alpha = backup.overlayAlpha;
                if (!(alpha > 0.0f) && backup.maxAlpha > 0.0f)
                    alpha = backup.maxAlpha;
                memory.Write<float>(backup.pawn + offsets::m_flFlashOverlayAlpha, alpha);
            }
        }
        else
        {
            memory.Write<float>(backup.pawn + offsets::flFlashDuration, 0.0f);
            if (offsets::m_flFlashOverlayAlpha)
                memory.Write<float>(backup.pawn + offsets::m_flFlashOverlayAlpha, 0.0f);
        }
    }
}
