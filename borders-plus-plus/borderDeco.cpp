#include "borderDeco.hpp"

#include <algorithm>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/rule/windowRule/WindowRule.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/helpers/math/CornerRadii.hpp>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprutils/memory/Casts.hpp>
using namespace Hyprutils::Memory;
using namespace Render::GL;
#include "BorderppPassElement.hpp"
#include "globals.hpp"

static size_t borderCount() {
    return std::clamp<Config::INTEGER>(vars.addBorders->value(), 0, static_cast<Config::INTEGER>(vars.borderSizes.size()));
}

CBordersPlusPlus::CBordersPlusPlus(PHLWINDOW pWindow) : IHyprWindowDecoration(pWindow), m_pWindow(pWindow) {
    m_lastWindowPos  = pWindow->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    m_lastWindowSize = pWindow->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
}

CBordersPlusPlus::~CBordersPlusPlus() {
    damageEntire();
}

SDecorationPositioningInfo CBordersPlusPlus::getPositioningInfo() {
    const auto                 PWINDOW = m_pWindow.lock();

    SDecorationPositioningInfo info;
    info.policy   = DECORATION_POSITION_STICKY;
    info.reserved = true;
    info.priority = 9990;
    info.edges    = DECORATION_EDGE_BOTTOM | DECORATION_EDGE_LEFT | DECORATION_EDGE_RIGHT | DECORATION_EDGE_TOP;

    if (m_fLastThickness == 0) {
        double size = 0;

        for (size_t i = 0; i < borderCount(); ++i) {
            if (!borderEnabled(i))
                continue;

            size += vars.borderSizes[i]->value();
        }

        info.desiredExtents = {{size, size}, {size, size}};
        m_fLastThickness    = size;
    } else if (!PWINDOW->m_ruleApplicator->decorate().valueOrDefault()) {
        info.desiredExtents = {{0, 0}, {0, 0}};
    } else
        info.desiredExtents = {{m_fLastThickness, m_fLastThickness}, {m_fLastThickness, m_fLastThickness}};

    return info;
}

void CBordersPlusPlus::onPositioningReply(const SDecorationPositioningReply& reply) {
    m_bAssignedGeometry = reply.assignedGeometry;
}

uint64_t CBordersPlusPlus::getDecorationFlags() {
    return DECORATION_PART_OF_MAIN_WINDOW;
}

eDecorationLayer CBordersPlusPlus::getDecorationLayer() {
    return DECORATION_LAYER_OVER;
}

std::string CBordersPlusPlus::getDisplayName() {
    return "Borders++";
}

bool CBordersPlusPlus::borderEnabled(size_t i) const {
    return !m_bNoBorders && !m_bNoBorder[i];
}

void CBordersPlusPlus::updateRules() {
    const auto PWINDOW       = m_pWindow.lock();
    const auto prevNoBorders = m_bNoBorders;
    const auto prevNoBorder  = m_bNoBorder;

    m_bNoBorders = false;
    m_bNoBorder  = {};

    if (PWINDOW->m_ruleApplicator->m_otherProps.props.contains(vars.noBordersRuleIdx))
        m_bNoBorders = truthy(PWINDOW->m_ruleApplicator->m_otherProps.props.at(vars.noBordersRuleIdx)->effect);

    for (size_t i = 0; i < m_bNoBorder.size(); ++i) {
        if (PWINDOW->m_ruleApplicator->m_otherProps.props.contains(vars.noBorderRuleIdx[i]))
            m_bNoBorder[i] = truthy(PWINDOW->m_ruleApplicator->m_otherProps.props.at(vars.noBorderRuleIdx[i])->effect);
    }

    if (prevNoBorders != m_bNoBorders || prevNoBorder != m_bNoBorder) {
        damageEntire();
        g_pDecorationPositioner->repositionDeco(this);
    }
}

void CBordersPlusPlus::draw(Render::CRenderContext& ctx, PHLMONITOR pMonitor, float const& a, const Render::SWindowRenderPresentation& presentation) {
    if (!validMapped(m_pWindow))
        return;

    const auto PWINDOW = m_pWindow.lock();

    if (!PWINDOW->m_ruleApplicator->decorate().valueOrDefault())
        return;

    CBorderPPPassElement::SBorderPPData data;
    data.deco = this;

    g_pHyprRenderer->addPassElement(ctx, makeUnique<CBorderPPPassElement>(data));
}

void CBordersPlusPlus::drawPass(Render::CRenderContext& ctx, PHLMONITOR pMonitor, const float& a) {
    const auto  PWINDOW = m_pWindow.lock();

    static auto PROUNDING   = CConfigValue<Config::INTEGER>("decoration:rounding");
    static auto PBORDERSIZE = CConfigValue<Config::INTEGER>("general:border_size");

    const auto  BORDERS      = borderCount();
    const auto  NATURALROUND = vars.naturalRounding->value();

    if (BORDERS < 1)
        return;

    if (m_bAssignedGeometry.width < m_seExtents.topLeft.x + 1 || m_bAssignedGeometry.height < m_seExtents.topLeft.y + 1)
        return;

    const auto PWORKSPACE      = PWINDOW->m_workspace;
    const auto WORKSPACEOFFSET = PWORKSPACE && !(PWINDOW->m_state & Desktop::View::WINDOW_STATE_PINNED) ? PWORKSPACE->m_renderOffset->value() : Vector2D();

    const auto RAWROUND      = PWINDOW->presentation().rounding();
    auto       rounding      = !RAWROUND.isRounded() ? Math::SCornerRadii{0.F} : RAWROUND.expanded(*PBORDERSIZE) * pMonitor->m_scale;
    const auto ROUNDINGPOWER = PWINDOW->presentation().roundingPower();
    const auto ORIGINALROUND = rounding;

    CBox       fullBox = m_bAssignedGeometry;
    fullBox.translate(g_pDecorationPositioner->getEdgeDefinedPoint(DECORATION_EDGE_BOTTOM | DECORATION_EDGE_LEFT | DECORATION_EDGE_RIGHT | DECORATION_EDGE_TOP, m_pWindow.lock()));

    fullBox.translate(PWINDOW->presentation().floatingOffset() - pMonitor->m_position + WORKSPACEOFFSET);

    if (fullBox.width < 1 || fullBox.height < 1)
        return;

    double fullThickness = 0;

    for (size_t i = 0; i < BORDERS; ++i) {
        if (!borderEnabled(i))
            continue;

        const int THISBORDERSIZE = vars.borderSizes[i]->value() == -1 ? *PBORDERSIZE : vars.borderSizes[i]->value();
        fullThickness += THISBORDERSIZE;
    }

    fullBox.expand(-fullThickness).scale(pMonitor->m_scale).round();

    int lastDrawn = -1;

    for (size_t i = 0; i < BORDERS; ++i) {
        if (!borderEnabled(i))
            continue;

        const int PREVBORDERSIZESCALED = lastDrawn < 0 ? 0 : (vars.borderSizes[lastDrawn]->value() == -1 ? *PBORDERSIZE : vars.borderSizes[lastDrawn]->value()) * pMonitor->m_scale;
        const int THISBORDERSIZE       = vars.borderSizes[i]->value() == -1 ? *PBORDERSIZE : vars.borderSizes[i]->value();

        if (lastDrawn >= 0) {
            rounding = !rounding.isRounded() ? Math::SCornerRadii{0.F} : rounding.expanded(PREVBORDERSIZESCALED);
            fullBox.x -= PREVBORDERSIZESCALED;
            fullBox.y -= PREVBORDERSIZESCALED;
            fullBox.width += PREVBORDERSIZESCALED * 2;
            fullBox.height += PREVBORDERSIZESCALED * 2;
        }

        if (fullBox.width < 1 || fullBox.height < 1)
            break;

        g_pHyprOpenGL->scissor(ctx, nullptr);

        g_pHyprOpenGL->renderBorder(ctx, fullBox, Config::CGradientValueData(CHyprColor{static_cast<uint64_t>(vars.borderColors[i]->value())}),
                                    CHyprOpenGLImpl::SBorderRenderData{.round         = NATURALROUND ? ORIGINALROUND : rounding,
                                                                       .roundingPower = ROUNDINGPOWER,
                                                                       .borderSize    = THISBORDERSIZE,
                                                                       .a             = a,
                                                                       .outerRound    = NATURALROUND ? ORIGINALROUND : Math::SCornerRadii{-1.F}});

        lastDrawn = i;
    }

    m_seExtents = {{fullThickness, fullThickness}, {fullThickness, fullThickness}};

    m_bLastRelativeBox = CBox{0, 0, m_lastWindowSize.x, m_lastWindowSize.y}.addExtents(m_seExtents);

    if (fullThickness != m_fLastThickness) {
        m_fLastThickness = fullThickness;
        g_pDecorationPositioner->repositionDeco(this);
    }
}

eDecorationType CBordersPlusPlus::getDecorationType() {
    return DECORATION_CUSTOM;
}

void CBordersPlusPlus::updateWindow(PHLWINDOW pWindow) {
    m_lastWindowPos  = pWindow->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    m_lastWindowSize = pWindow->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);

    damageEntire();
}

void CBordersPlusPlus::damageEntire() {
    CBox dm = m_bLastRelativeBox.copy().translate(m_lastWindowPos).expand(2);
    g_pHyprRenderer->damageBox(dm);
}
