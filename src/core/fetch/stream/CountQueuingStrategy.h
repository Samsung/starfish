/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifndef __StarfishCountQueuingStrategy__
#define __StarfishCountQueuingStrategy__
#include "binding/ScriptWrappable.h"
#include "core/fetch/stream/QueuingStrategyInit.h"

namespace Starfish {
class CountQueuingStrategy : public ScriptWrappable {
public:
    CountQueuingStrategy(ExecutionContext* context,
                         const QueuingStrategyInit& init)
        : ScriptWrappable(this)
        , m_context(context)
        , m_highWaterMark(init.highWaterMark())
    {
    }
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(CountQueuingStrategy)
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
