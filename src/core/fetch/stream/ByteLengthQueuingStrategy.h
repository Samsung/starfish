/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifndef __StarfishByteLengthQueuingStrategy__
#define __StarfishByteLengthQueuingStrategy__
#include "binding/ScriptWrappable.h"
#include "core/fetch/stream/QueuingStrategyInit.h"

namespace Starfish {
class ByteLengthQueuingStrategy : public ScriptWrappable {
public:
    ByteLengthQueuingStrategy(ExecutionContext* context,
                              const QueuingStrategyInit& init)
        : ScriptWrappable(this)
        , m_context(context)
        , m_highWaterMark(init.highWaterMark())
    {
    }
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(ByteLengthQueuingStrategy)
    double highWaterMark() const
    {
        return m_highWaterMark;
    }
    ScriptObject size();

private:
    ExecutionContext* m_context;
    double m_highWaterMark;
};
} // namespace Starfish
#endif
