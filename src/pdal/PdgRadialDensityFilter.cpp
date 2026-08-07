/******************************************************************************
 * Copyright (c) 2016, Bradley J Chambers (brad.chambers@gmail.com)
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions in the PDAL BSD
 * license are met. See LICENSE and NOTICE in this source tree.
 ****************************************************************************/

#include "PdgNeighborhood.hpp"

#include <pdg/Hybrid.hpp>

#include <pdal/Filter.hpp>
#include <pdal/KDIndex.hpp>
#include <pdal/StageFactory.hpp>
#include <pdal/util/ProgramArgs.hpp>

#include <cstddef>
#include <cstdlib>
#include <vector>

namespace pdal
{

// Exact compatibility wrapper for PDAL's radial-density stage. Radius search
// and the final count scaling both use the shared whole-view/tiled CUDA query;
// every unsupported or unqualified invocation retains the original KD3 path.
class PdgRadialDensityFilter final : public Filter
{
public:
    std::string getName() const override
    {
        return "filters.radialdensity";
    }

private:
    void addArgs(ProgramArgs& args) override
    {
        args.add("radius", "Radius", m_radius, 1.0);
    }

    void addDimensions(PointLayoutPtr layout) override
    {
        layout->registerDim(Dimension::Id::RadialDensity);
    }

    void computeKd(PointView& view)
    {
        const KD3Index& index = view.build3dIndex();
        log()->get(LogLevel::Debug) << "Computing densities...\n";
        const double factor =
            1.0 / ((4.0 / 3.0) * 3.14159 * (m_radius * m_radius * m_radius));
        for (PointRef point : view)
        {
            const PointIdList neighbors = index.radius(point, m_radius);
            point.setField(Dimension::Id::RadialDensity,
                           neighbors.size() * factor);
        }
    }

    void filter(PointView& view) override
    {
        const bool requireCuda = std::getenv("PDG_REQUIRE_CUDA_HYBRID");
        const bool requestCuda =
            !std::getenv("PDG_DISABLE_CUDA_HYBRID") &&
            (requireCuda || std::getenv("PDG_EXPERIMENTAL_CUDA_HYBRID"));
        const double factor =
            1.0 / ((4.0 / 3.0) * 3.14159 * (m_radius * m_radius * m_radius));
        std::vector<double> values(static_cast<std::size_t>(view.size()));
        const bool usedCuda =
            requestCuda && pdg_detail::tryCudaRadiusScaledValues(
                               view, m_radius, factor, values, requireCuda);
        if (requireCuda && !usedCuda)
            throwError(
                "required exact CUDA hybrid radialdensity path was not used");
        if (!usedCuda)
        {
            computeKd(view);
            return;
        }

        log()->get(LogLevel::Debug) << "Computing densities...\n";
        for (PointId point = 0; point < view.size(); ++point)
            view.setField(Dimension::Id::RadialDensity, point,
                          values[static_cast<std::size_t>(point)]);
    }

    double m_radius = 1.0;
};

static StaticPluginInfo const s_info{
    std::string(pdg::HybridRadialDensityStage),
    "Internal exact PDG shared-index radial-density filter", ""};

CREATE_STATIC_STAGE(PdgRadialDensityFilter, s_info)

} // namespace pdal
