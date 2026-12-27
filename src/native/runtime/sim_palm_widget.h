#pragma once
#include "hand_ui_presentation.h"
namespace Gdiplus { class Graphics; class RectF; }
namespace ts3vr {
// One connected presentation of a read-only Stock tab/page snapshot.
// Coordinates are a 1024-wide atlas region; no text or game state is authored.
using SimPageFramePainter = void (*)(Gdiplus::Graphics&, const HandUiPresentationItem&, float height);
using SimPageTilePainter = void (*)(Gdiplus::Graphics&, const Gdiplus::RectF&);
bool stock_sim_page_layout();
void draw_sim_palm_widget(Gdiplus::Graphics&, const HandUiPresentationItem&, float height,
                          SimPageFramePainter frame_painter = nullptr, uint32_t row_ink = 0xff30749b,
                          SimPageTilePainter tile_painter = nullptr);
std::vector<HandUiPageRegion> sim_palm_row_regions(Gdiplus::Graphics&,const HandUiPresentationItem&,float height);
float sim_palm_max_scroll(Gdiplus::Graphics&,const HandUiPresentationItem&,float height);
void draw_sim_page_icon(Gdiplus::Graphics&,uint32_t id,float x,float y,float size);
void draw_stock_style_global_icon(Gdiplus::Graphics&,uint32_t id,float x,float y,float size,bool enabled);
}
