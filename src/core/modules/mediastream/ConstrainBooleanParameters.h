/*
 * Copyright (c) 2022-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */
#if defined(STARFISH_ENABLE_WEBAUDIO)
#ifndef __StarfishMediaTrackConstrainBooleanParameters__
#define __StarfishMediaTrackConstrainBooleanParameters__

#include "binding/ScriptWrappable.h"

namespace Starfish {
class ExecutionContext;

struct ConstrainBooleanParameters : public gc {
    DEFINE_GETTER_SETTER_WITH_HASFLAG(double, exact, Exact)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(double, ideal, Ideal)

    bool m_exact{ false };
    bool m_ideal{ false };
    bool m_hasExact{ false };
    bool m_hasIdeal{ false };
};
} // namespace Starfish

#endif
#endif
