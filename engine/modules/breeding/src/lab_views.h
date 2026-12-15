#pragma once
// Private to the breeding module: one drawing function per part of the lab screen. Each is a port
// of the Godot version's view script of the same name (BreedLab, lab/*.gd).

#include "devibe/breeding/breeding_lab.h"
#include "lab_ui.h"

namespace devibe::breeding::views {

void drawButtons(const ui::Ui& ui, const BreedingLab& lab);
void drawField(ui::Ui ui, const BreedingLab& lab);    // field_view.gd: the ranch
void drawNest(ui::Ui ui, const BreedingLab& lab);     // nest_view.gd: the next generation's nest
void drawGallery(ui::Ui ui, const BreedingLab& lab);  // gallery_view.gd: the champions
void drawStatus(ui::Ui ui, const BreedingLab& lab);   // status_view.gd: phase, elapsed time, the moving mark
void drawCompare(ui::Ui ui, const BreedingLab& lab);  // compare_view.gd: the pair tab
void drawTree(ui::Ui ui, const BreedingLab& lab);     // pedigree_view.gd: the family tree tab
void drawHistory(ui::Ui ui, const BreedingLab& lab);  // history_view.gd: the evolution tab

}  // namespace devibe::breeding::views
