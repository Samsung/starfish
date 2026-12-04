/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifndef __StarfishQueuingStrategyInit__
#define __StarfishQueuingStrategyInit__

#include "StarfishBase.h"

namespace Starfish {

struct QueuingStrategyInit {
    DEFINE_GETTER_SETTER(double, highWaterMark, HighWaterMark);

private:
    double m_highWaterMark = 0;
};

} // namespace Starfish
#endif
