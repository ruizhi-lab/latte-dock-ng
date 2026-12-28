/*
    SPDX-FileCopyrightText: 2026 Ruizhi Zhong
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "liquidglass.h"

namespace KWin {

class LiquidGlassFactory : public EffectPluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID EffectPluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KPluginFactory)

  public:
    bool isSupported() const override { return LiquidGlassEffect::supported(); }

    bool enabledByDefault() const override { return LiquidGlassEffect::enabledByDefault(); }

    Effect *createEffect() const override { return new LiquidGlassEffect(); }
};

}

#include "main.moc"
