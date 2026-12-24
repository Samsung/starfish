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

#ifndef __StarfishStaticStrings__
#define __StarfishStaticStrings__

namespace Starfish {

#define STARFISH_ENUM_HTML_TAG_NAMES(F) \
    F(a)                                \
    F(abbr)                             \
    F(acronym)                          \
    F(address)                          \
    F(applet)                           \
    F(area)                             \
    F(article)                          \
    F(aside)                            \
    F(audio)                            \
    F(b)                                \
    F(base)                             \
    F(basefont)                         \
    F(bdi)                              \
    F(bdo)                              \
    F(bgsound)                          \
    F(big)                              \
    F(blockquote)                       \
    F(body)                             \
    F(br)                               \
    F(button)                           \
    F(canvas)                           \
    F(caption)                          \
    F(center)                           \
    F(cite)                             \
    F(code)                             \
    F(col)                              \
    F(colgroup)                         \
    F(command)                          \
    F(content)                          \
    F(data)                             \
    F(datalist)                         \
    F(dd)                               \
    F(del)                              \
    F(details)                          \
    F(dfn)                              \
    F(dialog)                           \
    F(dir)                              \
    F(div)                              \
    F(dl)                               \
    F(dt)                               \
    F(em)                               \
    F(embed)                            \
    F(fieldset)                         \
    F(figcaption)                       \
    F(figure)                           \
    F(font)                             \
    F(footer)                           \
    F(form)                             \
    F(frame)                            \
    F(frameset)                         \
    F(h1)                               \
    F(h2)                               \
    F(h3)                               \
    F(h4)                               \
    F(h5)                               \
    F(h6)                               \
    F(head)                             \
    F(header)                           \
    F(hgroup)                           \
    F(hr)                               \
    F(html)                             \
    F(i)                                \
    F(iframe)                           \
    F(image)                            \
    F(img)                              \
    F(input)                            \
    F(ins)                              \
    F(kbd)                              \
    F(keygen)                           \
    F(label)                            \
    F(layer)                            \
    F(legend)                           \
    F(li)                               \
    F(link)                             \
    F(listing)                          \
    F(main)                             \
    F(map)                              \
    F(mark)                             \
    F(marquee)                          \
    F(menu)                             \
    F(meta)                             \
    F(meter)                            \
    F(nav)                              \
    F(nobr)                             \
    F(noembed)                          \
    F(noframes)                         \
    F(nolayer)                          \
    F(noscript)                         \
    F(object)                           \
    F(ol)                               \
    F(optgroup)                         \
    F(option)                           \
    F(output)                           \
    F(p)                                \
    F(param)                            \
    F(plaintext)                        \
    F(pre)                              \
    F(progress)                         \
    F(q)                                \
    F(rp)                               \
    F(rt)                               \
    F(ruby)                             \
    F(s)                                \
    F(samp)                             \
    F(script)                           \
    F(section)                          \
    F(select)                           \
    F(source)                           \
    F(shadow)                           \
    F(slot)                             \
    F(small)                            \
    F(span)                             \
    F(strike)                           \
    F(strong)                           \
    F(style)                            \
    F(sub)                              \
    F(summary)                          \
    F(sup)                              \
    F(table)                            \
    F(tbody)                            \
    F(td)                               \
    F(template)                         \
    F(textarea)                         \
    F(tfoot)                            \
    F(th)                               \
    F(thead)                            \
    F(title)                            \
    F(tr)                               \
    F(track)                            \
    F(tt)                               \
    F(u)                                \
    F(ul)                               \
    F(var)                              \
    F(video)                            \
    F(wbr)                              \
    F(xmp)

#define STARFISH_ENUM_SVG_TAG_NAMES(F) \
    F(animate)                         \
    F(animateTransform)                \
    F(animateMotion)                   \
    F(svg)                             \
    F(switch)                          \
    F(rect)                            \
    F(line)                            \
    F(circle)                          \
    F(g)                               \
    F(path)                            \
    F(polygon)                         \
    F(polyline)                        \
    F(ellipse)                         \
    F(image)                           \
    F(text)                            \
    F(style)                           \
    F(script)                          \
    F(defs)                            \
    F(linearGradient)                  \
    F(radialGradient)                  \
    F(stop)                            \
    F(use)                             \
    F(clipPath)                        \
    F(mask)                            \
    F(tspan)                           \
    F(marker)                          \
    F(mpath)                           \
    F(symbol)                          \
    F(filter)                          \
    F(feBlend)                         \
    F(feFlood)                         \
    F(feColorMatrix)                   \
    F(feComponentTransfer)             \
    F(feComposite)                     \
    F(feConvolveMatrix)                \
    F(feDiffuseLighting)               \
    F(feDropShadow)                    \
    F(feSpotLight)                     \
    F(feGaussianBlur)                  \
    F(feImage)                         \
    F(feMerge)                         \
    F(feMergeNode)                     \
    F(feMorphology)                    \
    F(feOffset)                        \
    F(feSpecularLighting)              \
    F(fePointLight)                    \
    F(feDistantLight)                  \
    F(feTile)                          \
    F(feFuncA)                         \
    F(feFuncR)                         \
    F(feFuncB)                         \
    F(feFuncG)                         \
    F(feTurbulence)                    \
    F(feDisplacementMap)

#define STARFISH_ENUM_MATHML_TAG_NAMES(F) F(math)

#define STARFISH_ENUM_PSEUDO_SELECTORS(F)                          \
    F(Active, active, "active")                                    \
    F(After, after, "after")                                       \
    F(AnyLink, anyLink, "any-link")                                \
    F(Before, before, "before")                                    \
    F(Blank, blank, "blank")                                       \
    F(Checked, checked, "checked")                                 \
    F(Current, current, "current")                                 \
    F(Default, default, "default")                                 \
    F(Defined, defined, "defined")                                 \
    F(Dir, dir, "dir(")                                            \
    F(Disabled, disabled, "disabled")                              \
    F(Drop, drop, "drop")                                          \
    F(Empty, empty, "empty")                                       \
    F(Enabled, enabled, "enabled")                                 \
    F(FirstChild, firstChild, "first-child")                       \
    F(FirstLetter, firstLetter, "first-letter")                    \
    F(FirstLine, firstLine, "first-line")                          \
    F(FirstOfType, firstOfType, "first-of-type")                   \
    F(Focus, focus, "focus")                                       \
    F(FocusVisible, focusVisible, "focus-visible")                 \
    F(FocusWithin, focusWithin, "focus-within")                    \
    F(Future, future, "future")                                    \
    F(Has, has, "has(")                                            \
    F(Host, host, "host")                                          \
    F(HostFunction, hostFunction, "host(")                         \
    F(Hover, hover, "hover")                                       \
    F(InRange, inRange, "in-range")                                \
    F(Indeterminate, indeterminate, "indeterminate")               \
    F(Invalid, invalid, "invalid")                                 \
    F(Is, is, "is(")                                               \
    F(Lang, lang, "lang(")                                         \
    F(LastChild, lastChild, "last-child")                          \
    F(LastOfType, lastOfType, "last-of-type")                      \
    F(Link, link, "link")                                          \
    F(LocalLink, localLink, "local-link")                          \
    F(Modal, modal, "modal")                                       \
    F(Not, not, "not(")                                            \
    F(NthChild, nthChild, "nth-child(")                            \
    F(NthLastChild, nthLastChild, "nth-last-child(")               \
    F(NthLastOfType, nthLastOfType, "nth-last-of-type(")           \
    F(NthOfType, nthOfType, "nth-of-type(")                        \
    F(OnlyChild, onlyChild, "only-child")                          \
    F(OnlyOfType, onlyOfType, "only-of-type")                      \
    F(Optional, optional, "optional")                              \
    F(OutOfRange, outOfRange, "out-of-range")                      \
    F(Past, past, "past")                                          \
    F(Paused, paused, "paused")                                    \
    F(PlaceholderShown, placeholderShown, "placeholder-shown")     \
    F(Playing, playing, "playing")                                 \
    F(ReadOnly, readOnly, "read-only")                             \
    F(ReadWrite, readWrite, "read-write")                          \
    F(Required, required, "required")                              \
    F(Root, root, "root")                                          \
    F(Scope, scope, "scope")                                       \
    F(Selection, selection, "selection")                           \
    F(Target, target, "target")                                    \
    F(TargetCurrent, targetCurrent, "target-current")              \
    F(TargetWithin, targetWithin, "target-within")                 \
    F(UserInvalid, userInvalid, "user-invalid")                    \
    F(Valid, valid, "valid")                                       \
    F(Visited, visited, "visited")                                 \
    F(Where, where, "where(")                                      \
    F(Cue, cue, "cue")                                             \
    F(GrammarError, grammarError, "grammar-error")                 \
    F(Placeholder, placeholder, "placeholder")                     \
    F(SpellingError, spellingError, "spelling-error")              \
    F(Marker, marker, "marker")                                    \
    F(Nesting, nesting, "&")                                       \
    F(ScrollMarker, scrollMarker, "scroll-marker")                 \
    F(ScrollMarkerGroup, scrollMarkerGroup, "scroll-marker-group") \
    F(Backdrop, backdrop, "backdrop")                              \
    F(FullScreen, fullScreen, "fullscreen")                        \
    F(Slotted, slotted, "slotted(")

class StaticStrings : public gc {
    friend class QualifiedName;
    friend class AtomicString;

public:
    StaticStrings(Starfish* starfish);
    Starfish* m_starfish;
    AtomicString m_xhtmlNamespaceURI;
    AtomicString m_xlinkNamespaceURI;
    AtomicString m_xmlNamespaceURI;
    AtomicString m_xmlnsNamespaceURI;
    AtomicString m_svgNamespaceURI;
    AtomicString m_mathmlNamespaceURI;
    AtomicString m_xlink;
    AtomicString m_xml;
    AtomicString m_xmlns;
    AtomicString m_documentLocalName;
    AtomicString m_documentFragmentLocalName;
    AtomicString m_textLocalName;
    AtomicString m_cdataSectionLocalName;
    AtomicString m_commentLocalName;

    AtomicString m_true;
    AtomicString m_false;
    AtomicString m_asterisk;

// Pseudo Selectors
#define DEFINE_PSEUDO_SELECTORS(name, nameLower, ...) \
    AtomicString m_##nameLower##Selector;
    STARFISH_ENUM_PSEUDO_SELECTORS(DEFINE_PSEUDO_SELECTORS)
#undef DEFINE_PSEUDO_SELECTORS

// HTML Tag Names
#define DEFINE_HTML_LOCAL_NAMES(name) QualifiedName m_##name##TagName;
    STARFISH_ENUM_HTML_TAG_NAMES(DEFINE_HTML_LOCAL_NAMES)
#undef DEFINE_HTML_LOCAL_NAMES

// svg Tag Names
#define DEFINE_SVG_LOCAL_NAMES(name) QualifiedName m_svg##name##TagName;
    STARFISH_ENUM_SVG_TAG_NAMES(DEFINE_SVG_LOCAL_NAMES)
#undef DEFINE_SVG_LOCAL_NAMES

// MathML Tag Names
#define DEFINE_MATHML_LOCAL_NAMES(name) QualifiedName m_mathml##name##TagName;
    STARFISH_ENUM_MATHML_TAG_NAMES(DEFINE_MATHML_LOCAL_NAMES)
#undef DEFINE_MATHML_LOCAL_NAMES

    // Attribute Names
    QualifiedName m_id;
    QualifiedName m_name;
    QualifiedName m_class;
    QualifiedName m_localName;
    QualifiedName m_style;
    QualifiedName m_src;
    QualifiedName m_srcdoc;
    QualifiedName m_allow;
    QualifiedName m_allowfullscreen;
    QualifiedName m_width;
    QualifiedName m_height;
    QualifiedName m_rel;
    QualifiedName m_rev;
    QualifiedName m_href;
    QualifiedName m_hreflang;
    QualifiedName m_type;
    QualifiedName m_dir;
    QualifiedName m_color;
    QualifiedName m_face;
    QualifiedName m_size;
    QualifiedName m_charset;
    QualifiedName m_content;
    QualifiedName m_for;
    QualifiedName m_httpEquiv;
    QualifiedName m_contentLanguage;
    QualifiedName m_contentEditable;
    QualifiedName m_designMode;
    QualifiedName m_lang;
    QualifiedName m_cols;
    QualifiedName m_colspan;
    QualifiedName m_coords;
    QualifiedName m_cellspacing;
    QualifiedName m_cellpadding;
    QualifiedName m_char;
    QualifiedName m_rows;
    QualifiedName m_rowspan;
    QualifiedName m_bgcolor;
    QualifiedName m_shape;
    QualifiedName m_span;
    QualifiedName m_scope;
    QualifiedName m_disabled;
    QualifiedName m_display;
    QualifiedName m_media;
    QualifiedName m_value;
    QualifiedName m_defaultValue;
    QualifiedName m_title;
    QualifiedName m_align;
    QualifiedName m_max;
    QualifiedName m_maxlength;
    QualifiedName m_min;
    QualifiedName m_minlength;
    QualifiedName m_step;
    QualifiedName m_tabindex;
    QualifiedName m_formAction;
    QualifiedName m_action;
    QualifiedName m_enctype;
    QualifiedName m_method;
    QualifiedName m_target;
    QualifiedName m_formEnctype;
    QualifiedName m_formMethod;
    QualifiedName m_formTarget;
    QualifiedName m_checked;
    QualifiedName m_checkbox;
    QualifiedName m_radio;
    QualifiedName m_text;
    QualifiedName m_textlength;
    QualifiedName m_placeholder;
    QualifiedName m_selected;
    QualifiedName m_multiple;
    QualifiedName m_required;
    QualifiedName m_reversed;
    QualifiedName m_alt;
    QualifiedName m_scrolling;
    QualifiedName m_frameborder;
    QualifiedName m_autofocus;
    QualifiedName m_inert;
    QualifiedName m_async;
    QualifiedName m_defer;
    QualifiedName m_compact;
    QualifiedName m_cite;
    QualifiedName m_datetime;
    QualifiedName m_valuetype;
    QualifiedName m_nohref;
    QualifiedName m_download;
    QualifiedName m_ping;
    QualifiedName m_usemap;
    QualifiedName m_charoff;
    QualifiedName m_valign;
    QualifiedName m_link;
    QualifiedName m_alink;
    QualifiedName m_vlink;
    QualifiedName m_background;
    QualifiedName m_headers;
    QualifiedName m_abbr;
    QualifiedName m_nowrap;
    QualifiedName m_axis;
    QualifiedName m_tbodies;
    QualifiedName m_border;
    QualifiedName m_bordercolor;
    QualifiedName m_frame;
    QualifiedName m_rules;
    QualifiedName m_summary;
    QualifiedName m_referrerpolicy;
    QualifiedName m_integrity;
    QualifiedName m_event;
    QualifiedName m_nomodule;
    QualifiedName m_noshade;
    QualifiedName m_longdesc;
    QualifiedName m_hspace;
    QualifiedName m_vspace;
    QualifiedName m_version;
    QualifiedName m_clear;
    QualifiedName m_archive;
    QualifiedName m_code;
    QualifiedName m_codebase;
    QualifiedName m_codetype;
    QualifiedName m_standby;
    QualifiedName m_declare;
    QualifiedName m_securitypolicyviolation;
    QualifiedName m_nonce;
    QualifiedName m_crossorigin;
    QualifiedName m_leftmargin;
    QualifiedName m_rightmargin;
    QualifiedName m_topmargin;
    QualifiedName m_bottommargin;
    QualifiedName m_marginwidth;
    QualifiedName m_marginheight;
    QualifiedName m_dialog;
    QualifiedName m_gradientUnits;
    QualifiedName m_gradientTransform;
    QualifiedName m_spreadMethod;
    QualifiedName m_shadowRootMode;
    QualifiedName m_slot;
    QualifiedName m_hidden;
    QualifiedName m_filterUnits;
    QualifiedName m_primitiveUnits;
    QualifiedName m_result;

#ifdef STARFISH_ENABLE_MULTIMEDIA
    QualifiedName m_default;
    QualifiedName m_loop;
    QualifiedName m_muted;
    QualifiedName m_autoplay;
    QualifiedName m_preload;
    QualifiedName m_controls;
    QualifiedName m_controlsList;
    QualifiedName m_kind;
    QualifiedName m_srclang;
#endif
    QualifiedName m_label;
    QualifiedName m_dirname;
    QualifiedName m_readonly;
    QualifiedName m_fill;
    QualifiedName m_fillRule;
    QualifiedName m_opacity;
    QualifiedName m_strokeOpacity;
    QualifiedName m_fillOpacity;
    QualifiedName m_offset;
    QualifiedName m_stopOpacity;
    QualifiedName m_stopColor;
    QualifiedName m_stroke;
    QualifiedName m_strokeWidth;
    QualifiedName m_strokeLineCap;
    QualifiedName m_strokeLineJoin;
    QualifiedName m_strokeMiterLimit;
    QualifiedName m_strokeDasharray;
    QualifiedName m_strokeDashoffset;
    QualifiedName m_x;
    QualifiedName m_y;
    QualifiedName m_z;
    QualifiedName m_x1;
    QualifiedName m_y1;
    QualifiedName m_x2;
    QualifiedName m_y2;
    QualifiedName m_r;
    QualifiedName m_rx;
    QualifiedName m_ry;
    QualifiedName m_transform;
    QualifiedName m_transformOrigin;
    QualifiedName m_viewBox;
    QualifiedName m_preserveAspectRatio;
    QualifiedName m_d;
    QualifiedName m_points;
    QualifiedName m_cx;
    QualifiedName m_cy;
    QualifiedName m_fx;
    QualifiedName m_fy;
    QualifiedName m_fr;
    QualifiedName m_fontDashFamily;
    QualifiedName m_fontDashSize;
    QualifiedName m_start;
    QualifiedName m_clipPath;
    QualifiedName m_textAnchor;
    QualifiedName m_alignmentBaseline;
    QualifiedName m_orient;
    QualifiedName m_markerUnits;
    QualifiedName m_clipPathUnits;
    QualifiedName m_dx;
    QualifiedName m_dy;
    QualifiedName m_in;
    QualifiedName m_in1;
    QualifiedName m_in2;
    QualifiedName m_output;
    QualifiedName m_mode;
    QualifiedName m_orderX;
    QualifiedName m_orderY;
    QualifiedName m_kernelMatrix;
    QualifiedName m_divisor;
    QualifiedName m_bias;
    QualifiedName m_targetX;
    QualifiedName m_targetY;
    QualifiedName m_edgeMode;
    QualifiedName m_kernelUnitLengthX;
    QualifiedName m_kernelUnitLengthY;
    QualifiedName m_preserveAlpha;
    QualifiedName m_stdDeviation;
    QualifiedName m_stdDeviationX;
    QualifiedName m_stdDeviationY;
    QualifiedName m_surfaceScale;
    QualifiedName m_specularConstant;
    QualifiedName m_specularExponent;
    QualifiedName m_scale;
    QualifiedName m_xChannelSelector;
    QualifiedName m_yChannelSelector;
    QualifiedName m_operator;
    QualifiedName m_radius;
    QualifiedName m_radiusX;
    QualifiedName m_radiusY;
    QualifiedName m_diffuseConstant;
    QualifiedName m_k1;
    QualifiedName m_k2;
    QualifiedName m_k3;
    QualifiedName m_k4;
    QualifiedName m_azimuth;
    QualifiedName m_elevation;
    QualifiedName m_baseFrequency;
    QualifiedName m_baseFrequencyX;
    QualifiedName m_baseFrequencyY;
    QualifiedName m_numOctaves;
    QualifiedName m_seed;
    QualifiedName m_stitchTiles;
    QualifiedName m_slope;
    QualifiedName m_intercept;
    QualifiedName m_amplitude;
    QualifiedName m_exponent;
    QualifiedName m_tableValues;
    QualifiedName m_floodColor;
    QualifiedName m_floodOpacity;

    // SVG animate
    QualifiedName m_attributeName;
    QualifiedName m_beginEvent;
    QualifiedName m_endEvent;
    QualifiedName m_repeatEvent;
    QualifiedName m_repeatCount;
    QualifiedName m_calcMode;
    QualifiedName m_keySplines;
    QualifiedName m_dur;
    QualifiedName m_begin;
    QualifiedName m_from;
    QualifiedName m_to;
    QualifiedName m_values;
    QualifiedName m_path;

    // TTS SpeechSynthesisUtterance
    QualifiedName m_end;
    QualifiedName m_pause;
    QualifiedName m_resume;
    QualifiedName m_mark;
    QualifiedName m_boundary;
    QualifiedName m_voiceschanged;
    // xml:base
    QualifiedName m_xmlBase;
    // WAI-ARIA
    QualifiedName m_role;
    QualifiedName m_ariaHidden;
    QualifiedName m_ariaLabel;
    QualifiedName m_ariaLabelledby;
    QualifiedName m_ariaDescribedby;
    QualifiedName m_ariaChecked;
    QualifiedName m_ariaDisabled;
    QualifiedName m_ariaExpanded;
    QualifiedName m_ariaSelected;
    QualifiedName m_ariaLive;
    QualifiedName m_ariaAtomic;
    QualifiedName m_ariaBusy;
    QualifiedName m_ariaLevel;
    QualifiedName m_ariaPosinset;
    QualifiedName m_ariaSetsize;
    QualifiedName m_ariaValuenow;
    QualifiedName m_ariaValuemin;
    QualifiedName m_ariaValuemax;
    QualifiedName m_ariaModal;
    // Event Names
    QualifiedName m_click;
    QualifiedName m_onclick;
    QualifiedName m_change;
    QualifiedName m_onchange;
    QualifiedName m_mousedown;
    QualifiedName m_onmousedown;
    QualifiedName m_mousemove;
    QualifiedName m_onmousemove;
    QualifiedName m_mouseout;
    QualifiedName m_onmouseout;
    QualifiedName m_mouseenter;
    QualifiedName m_onmouseenter;
    QualifiedName m_mouseleave;
    QualifiedName m_onmouseleave;
    QualifiedName m_mouseover;
    QualifiedName m_onmouseover;
    QualifiedName m_mouseup;
    QualifiedName m_onmouseup;
    QualifiedName m_touchstart;
    QualifiedName m_touchmove;
    QualifiedName m_touchend;
    QualifiedName m_touchcancel;
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
    QualifiedName m_ontouchstart;
    QualifiedName m_ontouchmove;
    QualifiedName m_ontouchend;
    QualifiedName m_ontouchcancel;
#endif
    QualifiedName m_load;
    QualifiedName m_onload;
    QualifiedName m_submit;
    QualifiedName m_onsubmit;
    QualifiedName m_select;
    QualifiedName m_onselect;
    QualifiedName m_toggle;
    // ToggleEvent state string; core DOM, not multimedia-gated.
    QualifiedName m_closed;
    QualifiedName m_ontoggle;
    QualifiedName m_input;
    QualifiedName m_oninput;
    QualifiedName m_invalid;
    QualifiedName m_oninvalid;
    QualifiedName m_error;
    QualifiedName m_onerror;
    QualifiedName m_unload;
    QualifiedName m_onunload;
    QualifiedName m_pageshow;
    QualifiedName m_onpageshow;
    QualifiedName m_pagehide;
    QualifiedName m_onpagehide;
    QualifiedName m_visibilitychange;
    QualifiedName m_DOMContentLoaded;
    QualifiedName m_readystatechange;
    QualifiedName m_progress;
    QualifiedName m_abort;
    QualifiedName m_timeout;
    QualifiedName m_loadend;
    QualifiedName m_loadstart;
    QualifiedName m_enter;
    QualifiedName m_exit;
    QualifiedName m_blur;
    QualifiedName m_onblur;
    QualifiedName m_focus;
    QualifiedName m_onfocus;
    QualifiedName m_focusin;
    QualifiedName m_onfocusin;
    QualifiedName m_focusout;
    QualifiedName m_onfocusout;
    QualifiedName m_wheel;
    QualifiedName m_onwheel;
    QualifiedName m_scroll;
    QualifiedName m_onscroll;
    QualifiedName m_reset;
    QualifiedName m_resize;
    QualifiedName m_onresize;
    QualifiedName m_fullscreenchange;
    QualifiedName m_fullscreenerror;
    QualifiedName m_webkitfullscreenchange;
    QualifiedName m_storage;
    QualifiedName m_onstorage;
    QualifiedName m_message;
    QualifiedName m_onmessage;
    QualifiedName m_messageerror;
    QualifiedName m_onmessageerror;
    QualifiedName m_animationstart;
    QualifiedName m_animationend;
    QualifiedName m_animationcancel;
    QualifiedName m_finish;
    QualifiedName m_cancel;
    QualifiedName m_remove;
    QualifiedName m_transitionstart;
    QualifiedName m_transitionend;
    QualifiedName m_transitioncancel;
    QualifiedName m_open;
    QualifiedName m_ttsstart;
    QualifiedName m_onttsstart;
    QualifiedName m_ttsend;
    QualifiedName m_onttsend;
    QualifiedName m_popstate;
    QualifiedName m_pointerdown;
    QualifiedName m_onpointerdown;
    QualifiedName m_pointermove;
    QualifiedName m_onpointermove;
    QualifiedName m_pointerup;
    QualifiedName m_onpointerup;
    QualifiedName m_pointerover;
    QualifiedName m_pointerenter;
    QualifiedName m_pointercancel;
    QualifiedName m_pointerout;
    QualifiedName m_pointerleave;
    QualifiedName m_gotpointercapture;
    QualifiedName m_lostpointercapture;
    QualifiedName m_slotchange;
    QualifiedName m_onbegin;
    QualifiedName m_onend;
    QualifiedName m_onrepeat;
    QualifiedName m_hashchange;
    QualifiedName m_unhandledrejection;
    QualifiedName m_rejectionhandled;
    QualifiedName m_loading;
    QualifiedName m_loaded;
    QualifiedName m_loadingdone;
    QualifiedName m_loadingerror;

#if defined(STARFISH_ENABLE_SERVICE_WORKER) || \
    defined(STARFISH_ENABLE_WEBRTC) || defined(STARFISH_ENABLE_WEBAUDIO)
    QualifiedName m_statechange;
#if defined(STARFISH_ENABLE_WEBAUDIO)
    QualifiedName m_sinkchange;
#endif
    QualifiedName m_updatefound;
#endif
#if defined(STARFISH_ENABLE_SERVICE_WORKER)
    QualifiedName m_controllerchange;
    QualifiedName m_install;
    QualifiedName m_activate;
#endif
#if defined(STARFISH_ENABLE_SHARED_WORKER)
    QualifiedName m_connect;
#endif
#if defined(STARFISH_ENABLE_SERVICE_WORKER)
    QualifiedName m_fetch;
#endif
#if defined(STARFISH_ENABLE_WEBAUDIO) || defined(STARFISH_ENABLE_IDB)
    QualifiedName m_complete;
#endif
#if defined(STARFISH_ENABLE_WEBAUDIO)
    QualifiedName m_audioprocess;
#endif
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    QualifiedName m_processorerror;
#endif
#ifdef STARFISH_ENABLE_MULTIMEDIA
    QualifiedName m_cuechange;
    QualifiedName m_sourceopen;
    QualifiedName m_sourceended;
    QualifiedName m_sourceclose;
    QualifiedName m_removesourcebuffer;
    QualifiedName m_addsourcebuffer;
    QualifiedName m_updatestart;
    QualifiedName m_update;
    QualifiedName m_updateend;
    QualifiedName m_suspend;
    QualifiedName m_emptied;
    QualifiedName m_stalled;
    QualifiedName m_loadedmetadata;
    QualifiedName m_loadeddata;
    QualifiedName m_onloadeddata;
    QualifiedName m_canplay;
    QualifiedName m_canplaythrough;
    QualifiedName m_playing;
    QualifiedName m_waiting;
    QualifiedName m_seeking;
    QualifiedName m_seeked;
    QualifiedName m_ended;
    QualifiedName m_durationchange;
    QualifiedName m_timeupdate;
    QualifiedName m_play;
    QualifiedName m_ratechange;
    QualifiedName m_volumechange;
#endif
    QualifiedName m_keydown;
    QualifiedName m_keypress;
    QualifiedName m_keyup;
    QualifiedName m_onkeydown;
    QualifiedName m_onkeypress;
    QualifiedName m_compositionstart;
    QualifiedName m_compositionupdate;
    QualifiedName m_compositionend;
    // xlink attribute names
    QualifiedName m_xlinkType;
    QualifiedName m_xlinkHref;
    QualifiedName m_xlinkRole;
    QualifiedName m_xlinkArcrole;
    QualifiedName m_xlinkTitle;
    QualifiedName m_xlinkShow;
    QualifiedName m_xlinkActuate;
    QualifiedName m_xlinkLabel;
    QualifiedName m_xlinkFrom;
    QualifiedName m_xlinkTo;
    QualifiedName m_close;
    QualifiedName m_mask;
    QualifiedName m_maskType;
    QualifiedName m_tspan;
    QualifiedName m_filter;
    QualifiedName m_maskUnits;
    QualifiedName m_maskContentUnits;

#ifdef STARFISH_ENABLE_WEBRTC
    QualifiedName m_srcObject;
    QualifiedName m_track;
    QualifiedName m_negotiationneeded;
    QualifiedName m_icecandidate;
    QualifiedName m_icecandidateerror;
    QualifiedName m_signalingstatechange;
    QualifiedName m_iceconnectionstatechange;
    QualifiedName m_icegatheringstatechange;
    QualifiedName m_connectionstatechange;
    QualifiedName m_datachannel;
    QualifiedName m_bufferedamountlow;
    QualifiedName m_closing;
#endif

#if defined(STARFISH_ENABLE_IDB)
    QualifiedName m_success;
    QualifiedName m_upgradeneeded;
#endif

    String* m_overflowString;

    // PointerEvent.pointerType values. Held here so that the per-event
    // dispatch does not allocate a fresh string for every pointer event.
    // https://w3c.github.io/pointerevents/#dom-pointerevent-pointertype
    String* m_pointerTypeMouse;
    String* m_pointerTypeTouch;
    String* m_optionDropdownMarkerMarkup;

protected:
};
} // namespace Starfish

#endif
