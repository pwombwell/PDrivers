#ifndef PDRIVERPDF_PLOTDRAW_H
#define PDRIVERPDF_PLOTDRAW_H

#include "Common/PlotCommon.h"
#include "Core/Device.h"

MyError plot_draw_start(PlotDrawMode mode, CoreJobWS& coreJob);
MyError plot_draw_move(const Draw::Point& point, CoreJobWS& coreJob);
MyError plot_draw_line(const Draw::Point& point, CoreJobWS& coreJob);
MyError plot_draw_bezier(const Draw::Point& control1,
                         const Draw::Point& control2,
                         const Draw::Point& endPoint,
                         CoreJobWS& coreJob);
MyError plot_draw_close(CoreJobWS& coreJob);
MyError plot_draw_finish(PlotDrawMode mode, CoreJobWS& coreJob);

#endif
