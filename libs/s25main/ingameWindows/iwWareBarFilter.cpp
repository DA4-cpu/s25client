// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWareBarFilter.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlWareBar.h"
#include "gameData/const_gui_ids.h"
#include <mygettext/mygettext.h>

namespace {
constexpr unsigned MARGIN = 6;
constexpr unsigned WIDTH = 170;
constexpr unsigned ROW_HEIGHT = 24;
} // namespace

iwWareBarFilter::iwWareBarFilter(const DrawPoint& pos)
    : iwFlat(CGI_WAREBAR_FILTER, pos,
             Extent(WIDTH + 2u * MARGIN,
                    static_cast<unsigned>(ctrlWareBar::GetFilters().size()) * ROW_HEIGHT + 2u * MARGIN - 2u),
             _("Ware bar"))
{
    const auto& filters = ctrlWareBar::GetFilters();
    for(unsigned i = 0; i < filters.size(); ++i)
        AddFlatButton(i, DrawPoint(MARGIN, static_cast<int>(MARGIN + i * ROW_HEIGHT)), Extent(WIDTH, ROW_HEIGHT - 2u),
                      filters[i].title, filters[i].tooltip);
    CheckButton(0, static_cast<unsigned>(filters.size()), ctrlWareBar::GetFilter());
}

void iwWareBarFilter::Msg_ButtonClick(const unsigned ctrl_id)
{
    ctrlWareBar::SetFilter(ctrl_id);
    Close();
}
