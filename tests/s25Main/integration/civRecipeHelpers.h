// Copyright (C) 2026 DA4-cpu
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameData/CivContentDesc.h"
#include <vector>

namespace civTest {

/// Macht aus inputs und outputs der Werkstatt eine Gruppe (recipes) mit weiteren Produkten: Jeder Arbeitsschritt bringt
/// dann alle weiter
inline void addProducts(WorkshopDesc& workshop, const std::vector<OutputDesc>& further)
{
    RecipeDesc recipe;
    recipe.inputs = workshop.inputs;
    for(unsigned i = 0; i < workshop.outputs.size(); ++i)
    {
        OutputDesc product;
        product.tags = workshop.outputs[i];
        if(i < workshop.outputSteps.size())
            product.steps = workshop.outputSteps[i];
        recipe.outputs.push_back(product);
    }
    recipe.outputs.insert(recipe.outputs.end(), further.begin(), further.end());
    workshop.inputs.clear();
    workshop.outputs.clear();
    workshop.outputSteps.clear();
    workshop.outputTechs.clear();
    workshop.recipes = {recipe};
}

/// Ein Produkt mit steps = 1
inline OutputDesc makeOutput(const TagQuery& tags, const std::string& technology = "")
{
    OutputDesc result;
    result.tags = tags;
    result.technology = technology;
    return result;
}

/// Ein Produkt mit fester Menge je Arbeitsschritt in Hundertsteln
inline OutputDesc makeFixedOutput(const TagQuery& tags, const unsigned amount)
{
    OutputDesc result;
    result.tags = tags;
    result.fixedAmount = amount;
    return result;
}

} // namespace civTest
