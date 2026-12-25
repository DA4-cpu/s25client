// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "iwWareBarFilter.h"
#include "WindowManager.h"
#include "controls/ctrlFlatButton.h"
#include "controls/ctrlWareBar.h"
#include "gameData/const_gui_ids.h"
#include <mygettext/mygettext.h>

namespace {
constexpr unsigned MARGIN = 6;
constexpr unsigned WIDTH = 170;
constexpr unsigned ROW_HEIGHT = 24;

const std::vector<ctrlWareBar::Filter>& getEntries(const iwWareBarFilter::Kind kind)
{
    return kind == iwWareBarFilter::Kind::Filter ? ctrlWareBar::GetFilters() : ctrlWareBar::GetSortings();
}
} // namespace

iwWareBarFilter::iwWareBarFilter(const Kind kind, const DrawPoint& pos)
    : iwFlat(
      CGI_WAREBAR_FILTER, pos,
      Extent(WIDTH + 2u * MARGIN, static_cast<unsigned>(getEntries(kind).size()) * ROW_HEIGHT + 2u * MARGIN - 2u),
      kind == Kind::Filter ? _("Ware bar") : _("Sort by")),
      kind_(kind)
{
    const auto& entries = getEntries(kind);
    for(unsigned i = 0; i < entries.size(); ++i)
        AddFlatButton(i, DrawPoint(MARGIN, static_cast<int>(MARGIN + i * ROW_HEIGHT)), Extent(WIDTH, ROW_HEIGHT - 2u),
                      entries[i].title, entries[i].tooltip);
    const unsigned chosen =
      kind == Kind::Filter ? ctrlWareBar::GetFilter() : static_cast<unsigned>(ctrlWareBar::GetSorting());
    CheckButton(0, static_cast<unsigned>(entries.size()), chosen);
    if(kind == Kind::Sorting)
        GetCtrl<ctrlFlatButton>(chosen)->SetSortArrow(true, ctrlWareBar::IsSortDescending());
}

void iwWareBarFilter::Toggle(const Kind kind, const DrawPoint& pos)
{
    const auto* wnd = dynamic_cast<const iwWareBarFilter*>(WINDOWMANAGER.FindNonModalWindow(CGI_WAREBAR_FILTER));
    if(wnd && wnd->kind_ == kind)
        WINDOWMANAGER.Close(CGI_WAREBAR_FILTER);
    else
        WINDOWMANAGER.ReplaceWindow(std::make_unique<iwWareBarFilter>(kind, pos));
}

void iwWareBarFilter::Msg_ButtonClick(const unsigned ctrl_id)
{
    if(kind_ == Kind::Filter)
        ctrlWareBar::SetFilter(ctrl_id);
    else
        ctrlWareBar::SortBy(static_cast<ctrlWareBar::Sorting>(ctrl_id));
    Close();
}
