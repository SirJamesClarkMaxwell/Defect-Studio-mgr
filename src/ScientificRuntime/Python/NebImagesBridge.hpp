#pragma once

#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Core/JobSystem/JobSystemTypes.hpp"
#include "Core/Utils/Path.hpp"
#include "Domain/Diffusion/Neb.hpp"
#include "ScientificRuntime/Python/ScriptRunner.hpp"

namespace DefectStudio
{
	struct NebBuildRequest
	{
		glm::dmat3 cell{1.0};
		std::vector<std::string> species;
		std::vector<std::vector<glm::dvec3>> images; // ends included, starting guess
		bool idpp = false;
		std::vector<int> fixedAtoms; // kept where `images` puts them (curve atoms)
		Path outputDirectory;        // empty = do not write; else out/00..NN/POSCAR in atom order
		std::string provenanceJson;  // written as out/neb_images.json when not empty
	};

	// scripts/python/examples/neb_images.py (task 120): structures of a NEB folder through puntukas
	// (energies from OUTCAR via VaspRunRecordIO on the same thread), and IDPP + POSCAR writing through ASE.
	// PoscarWriter is not used for images: it sorts atoms, which would break the image-to-image correspondence.
	class NebImagesBridge final
	{
	public:
		[[nodiscard]] Result<std::vector<Diffusion::NebImage>> ReadImages(const Path &folder) const;
		[[nodiscard]] Result<std::vector<std::vector<glm::dvec3>>> BuildImages(const NebBuildRequest &request) const;

	private:
		ScriptRunner m_ScriptRunner;
	};

	// Either a read of `folder` or a build of `request`, off the main thread.
	class NebImagesJob final : public IJob
	{
	public:
		explicit NebImagesJob(Path folder);
		explicit NebImagesJob(NebBuildRequest request);

		[[nodiscard]] std::string GetName() const override;
		[[nodiscard]] std::string GetType() const override { return "NebImagesJob"; }
		void Execute(JobContext &context) override;

		[[nodiscard]] bool IsRead() const noexcept { return !m_Build.has_value(); }
		[[nodiscard]] const Path &GetFolder() const noexcept { return m_Folder; }
		[[nodiscard]] const std::optional<std::vector<Diffusion::NebImage>> &GetImages() const noexcept { return m_Images; }
		[[nodiscard]] const std::optional<std::vector<std::vector<glm::dvec3>>> &GetBuilt() const noexcept { return m_Built; }
		[[nodiscard]] const std::optional<NebBuildRequest> &GetRequest() const noexcept { return m_Build; }

	private:
		Path m_Folder;
		std::optional<NebBuildRequest> m_Build;
		NebImagesBridge m_Bridge;
		std::optional<std::vector<Diffusion::NebImage>> m_Images;
		std::optional<std::vector<std::vector<glm::dvec3>>> m_Built;
	};
} // namespace DefectStudio
