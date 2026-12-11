/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishHTMLInputElement__
#define __StarfishHTMLInputElement__

#include "core/dom/HTMLTextEditable.h"

namespace Starfish {
class Event;
class FileList;
class ImageButtonResourceClient;
class ImageResource;
class HTMLInputElement : public HTMLTextEditable {
    const int DEFAULT_SIZE = 20;
    const int CARET_THICKNESS = 2;
    friend class FrameInputBox;

public:
    HTMLInputElement(Document* document, const QualifiedName& qname);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual bool isHTMLInputElement() const override;

    virtual void didAttributeChanged(QualifiedName name, Optional<String*> old,
                                     String* value, bool attributeCreated,
                                     bool attributeRemoved) override;
    bool isPlaceholderVisible() override;

    // 4.10 Interface Input
    String* type() override;
    bool checked();
    void setChecked(bool checked);
    bool defaultChecked();
    void setDefaultChecked(bool checked);

    String* placeholder();
    void setPlaceholder(String* target);

    uint32_t size();
    void setSize(String* size);

    // Other methods
    void setCheckedness(bool checked);
    bool handleDefaultEvent(Event* event) override;
    int imageX() const;
    int imageY() const;
    Optional<ImageResource*> imageButtonResource() const;
    void didNodeInsertedToDocumentTree() override;
    void didNodeAdopted(Document* oldDocument) override;
    virtual bool shouldCreateFrameText() override;
    bool supportsFocus() override;

    virtual void styleForPresentationAttribute(
        CSSStyleValuePairVectorHolder& cssValues,
        MatchedStyleRules<>& matchedRules,
        Optional<const MutablePropertyValueList*> cssCustomValues) override;

    static String* obscurePhrase(String* phrase);
    static String* checkboxTickSymbol();

    virtual String* visibleValue() override;
    static bool typeSupportsDirname(String* type);
    virtual bool isEditableType() override;
    virtual bool ignoreLineBreaks() override;
    // A text field whose width comes from its size attribute (HTML 15.5.6).
    bool isSizableType();

    bool firstDefaultValue();
    void setFirstDefaultValue(bool firstDefaultValue);

    String* defaultValue();
    void setDefaultValue(String* defaultValue);
    virtual String* value() override;
    void setValue(String* value) override;
    // The value IDL attribute; a script-set value moves the caret to the end.
    String* apiValue()
    {
        return value();
    }
    void setApiValue(String* value);

    bool selectionAPIApplies() override;
    Optional<uint32_t> selectionStart();
    Optional<uint32_t> selectionEnd();
    Optional<String*> selectionDirection();

    String* max();
    void setMax(String* max);
    String* min();
    void setMin(String* min);

    String* step();
    void setStep(String* step);

    // Where the thumb sits along the track: 0 at the minimum, 1 at the
    // maximum. Used by the layout box that paints the range control.
    double rangeValueFraction();

    double valueAsNumber();
    void setValueAsNumber(double value);
    void stepUp(int32_t n);
    void stepDown(int32_t n);

    bool hasActivationBehavior() override;
    void activationBehavior() override;
    void legacyPreActivationBehavior() override;
    void legacyCanceledActivationBehavior() override;

    Node* clone() override;
    virtual void reset() override;

    virtual bool isListedElement() override;

    virtual bool isResettableElement() override
    {
        return true;
    }
    virtual bool shouldUsePlaceholder() override;

    Optional<FileList*> files();
    void setFiles(Optional<FileList*> files);

protected:
private:
    void toggleChecked();
    void updateCheckedness(bool checked);
    void sanitizeValue();

    Optional<HTMLInputElement*> findRadioInGroup(
        const std::function<bool(HTMLInputElement*)>& match);
    void resetRadioButtons();
    Optional<HTMLInputElement*> getCurrentCheckedRadioButton();
    bool isInSameRadioButtonGroup(HTMLInputElement* other);

    double minimum();
    double maximum();
    bool allowedValueStep(double* ret);
    double stepBase();
    double defaultValueForRangeType();
    double alignToAllowedValueStep(double val, double stepVal, double min,
                                   double max);
    String* sanitizedRangeValue(String* input);
    void applyStep(int64_t n);

    // User interaction with a range control: keys step the value, a pointer
    // drags the thumb.
    bool handleRangeEvent(Event* event);
    bool handleRangeKeydown(KeyboardEvent* event);
    bool draggingRange();
    void endRangeDrag();
    void moveRangeThumbTo(double pageX, double pageY);
    void setRangeValueByUser(double value);
    void commitRangeValue(double valueBefore);

    bool m_checkness;
    bool m_dirtyCheckness;
    bool m_previousCheckness;

    Optional<HTMLInputElement*> m_previousCheckedRadioButton;

    // The value when a pointer drag began; change fires on release only if
    // the drag moved it. The drag itself is the pointer capture held on the
    // browsing context, so nothing here can outlive it.
    double m_rangeValueAtDragStart;

    void updateImageButtonResource();
    Optional<ImageButtonResourceClient*> m_imageButtonClient;
    Optional<FileList*> m_selectedFiles;
};
} // namespace Starfish

#endif
