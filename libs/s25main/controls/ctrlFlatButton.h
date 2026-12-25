// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "controls/ctrlButton.h"
#include <string>

class glFont;

/// Knopf im Aussehen von flatStyle.h. Gedrückt (SetChecked) zeigt er an, was gerade gewählt ist, z. B. eine Kategorie.
/// Mit einer Zahl am rechten Rand (SetNumber) steht der Text links
class ctrlFlatButton : public ctrlButton
{
public:
    ctrlFlatButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, std::string text,
                   const std::string& tooltip = "", const glFont* font = nullptr);

    void SetText(const std::string& text) { text_ = text; }
    const std::string& GetText() const { return text_; }
    /// Text am rechten Rand, leer: keiner
    void SetNumber(const std::string& number) { number_ = number; }
    const std::string& GetNumber() const { return number_; }
    /// Bild links vor dem Text, der dann auch links steht
    void SetIcon(ITexture* icon) { icon_ = icon; }

protected:
    void Draw_() override;
    void DrawContent() const override;

private:
    std::string text_, number_;
    ITexture* icon_ = nullptr;
    const glFont* font_;
};
