/*
 * Copyright (C) 2010 Google, Inc. All Rights Reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#include "StarfishConfig.h"
#include "HTMLParser.h"
#include "AtomicHTMLToken.h"

#include "core/page/Window.h"
#include "core/dom/Document.h"
#include "core/dom/builder/html/HTMLDocumentBuilder.h"
#include "core/dom/HTMLElement.h"
#include "core/dom/HTMLScriptElement.h"
#include "core/dom/svg/SVGScriptElement.h"
#include "core/dom/CustomElementRegistry.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/GlobalScope.h"
#include "core/page/WebBase.h"
#include "core/modules/message_loop/MessageLoop.h"

namespace Starfish {

Optional<HTMLInputStream*> HTMLParser::inputForBlockingScript(
    Document* document, bool parserBlocking)
{
    Optional<DocumentBuilder*> builder = document->documentBuilder();
    if (!parserBlocking || !builder || !builder->isHTMLDocumentBuilder()) {
        return {};
    }
    Optional<HTMLParser*> parser = builder->asHTMLDocumentBuilder()->parser();
    return parser ? parser->input() : nullptr;
}

void HTMLParser::startParse()
{
    m_document->setInParsing(true);
}

void HTMLParser::endParse()
{
    m_treeBuilder.flush();
    m_treeBuilder.finished();
    m_treeBuilder.detach();
    m_document->setInParsing(false);
    if (!m_treeBuilder.isParsingFragment()) {
        m_document->setReadyState(DocumentReadyStateInteractive);
        m_document->endDocumentParsing();
        m_document->notifyDomContentLoaded();
    }
}

// Kept out of parseStep: Tizen 5.0's GCC 6.2 hits an internal compiler error
// (refs_may_alias_p_1) when the insertion point record lives inside that loop.
bool HTMLParser::executeBlockingScript(bool forceSync)
{
    // Hide the rest of the source until this parser-inserted script
    // returns. Nested writes share the tokenizer at its insertion
    // point.
    InsertionPointRecord insertionPoint(&m_input);
    TextPosition pos;

    Element* scriptElement = m_treeBuilder.takeScriptToProcess(pos);
    if (scriptElement->isHTMLScriptElement()) {
        CustomElementReactionStack reactionStack;
        auto* script = scriptElement->asHTMLScriptElement();
        script->clearParserInserted();
        auto lineOffset = std::max(0, pos.m_line.zeroBasedInt());
        bool shouldStop = script->executeScript(forceSync, true, lineOffset);
        script->markScriptExecuted();
        return shouldStop;
    }
    if (scriptElement->isSVGScriptElement()) {
        CustomElementReactionStack reactionStack;
        auto* script = scriptElement->asSVGScriptElement();
        script->clearParserInserted();
        bool shouldStop = script->executeScript(forceSync, true);
        script->markScriptExecuted();
        return shouldStop;
    }
    return false;
}

void HTMLParser::parseStep(bool shouldEndParseWhenThereIsNoToken)
{
    if (m_waitingForScript && !m_document->currentScript()) {
        return;
    }
    while (true) {
        if (m_treeBuilder.hasParserBlockingScript()) {
            const bool forceSync = !shouldEndParseWhenThereIsNoToken &&
                                   (!m_document->openFunctionExplicitCalled() ||
                                    m_document->currentScript());
            if (executeBlockingScript(forceSync)) {
                m_waitingForScript = true;
                break;
            }
        }

        if (!m_tokenizer.nextToken(m_input.current(), token())) {
            if (shouldEndParseWhenThereIsNoToken) {
                // A document stream ends only after parser-inserted scripts
                // have had their chance to write. The tree builder needs the
                // EOF token even for an empty document, and the tokenizer to
                // finish a character reference at the end of a fragment.
                if (!m_input.haveSeenEndOfFile()) {
                    m_input.markEndOfFile();
                    continue;
                }
                endParse();
            } else {
                m_treeBuilder.flush();
            }
            break;
        }
        HTMLToken& rawToken = token();
        AtomicHTMLToken at(m_starfish, rawToken);

        // We clear the rawToken in case constructTreeFromAtomicToken
        // synchronously re-enters the parser. We don't clear the token
        // immediately
        // for Character tokens because the AtomicHTMLToken avoids copying the
        // characters by keeping a pointer to the underlying buffer in the
        // HTMLToken. Fortunately, Character tokens can't cause us to re-enter
        // the parser.
        //
        // FIXME: Stop clearing the rawToken once we start running the parser
        // off
        // the main thread or once we stop allowing synchronous JavaScript
        // execution from parseAttribute.
        if (rawToken.type() != HTMLToken::Character) {
            rawToken.clear();
        }

        m_treeBuilder.constructTree(&at);

        if (!rawToken.isUninitialized()) {
            STARFISH_ASSERT(rawToken.type() == HTMLToken::Character);
            rawToken.clear();
        }
    }
}

void HTMLParser::resume()
{
    m_waitingForScript = false;
    // The script-created stream stays open until document.close supplies EOF.
    // https://html.spec.whatwg.org/#closing-the-input-stream
    parseStep(!m_document->openFunctionExplicitCalled() ||
              m_input.haveSeenEndOfFile());
}

// https://w3c.github.io/DOM-Parsing/#dfn-fragment-parsing-algorithm
DocumentFragment* fragmentParsingAlgorithm(Document* document, String* src,
                                           Element* contextElement)
{
    DocumentFragment* df = document->createDocumentFragment();
    HTMLParser parser(document->starfish(), df, contextElement, src);
    parser.startParse();
    parser.parseStep();
    return df;
}

} // namespace Starfish
