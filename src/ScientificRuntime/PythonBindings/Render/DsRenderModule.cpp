// ds_render: offscreen PNG of a structure (+ one signed grid drawn as +/- isosurfaces) through the
// app's own OpenGL backend, for thesis figures. Python passes plain arrays (lattice, species,
// Cartesian positions, grid); everything else - atom styles, auto bonds, meshes, shaders,
// lighting - is the app's. Hidden GLFW 4.3 core window as in tests/Renderer/Gl/GlTestContext.
#include "Core/dspch.hpp"

#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <stb_image_write.h>

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/array.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include "Core/Assets/AssetManager.hpp"
#include "Domain/Crystal/BondGenerator.hpp"
#include "Renderer/OpenGl/FrameBufferReadback.hpp"
#include "Renderer/OpenGl/OpenGlRendererBackend.hpp"
#include "Renderer/RendererAssetBundle.hpp"
#include "Renderer/RendererViewCamera.hpp"
#include "Renderer/RendererWindowState.hpp"
#include "Renderer/StructureRendererDataBuilder.hpp"

namespace nb = nanobind;

namespace DefectStudio
{
	namespace
	{
		using Matrix3 = nb::ndarray<const double, nb::shape<3, 3>, nb::c_contig, nb::device::cpu>;
		using Positions = nb::ndarray<const double, nb::shape<-1, 3>, nb::c_contig, nb::device::cpu>;
		using Grid = nb::ndarray<const float, nb::ndim<3>, nb::c_contig, nb::device::cpu>;
		using ExtraBond = std::array<int, 5>; // i, j, periodic shift of j (a, b, c)

		class HiddenGlWindow
		{
		public:
			HiddenGlWindow()
			{
				if (glfwInit() != GLFW_TRUE)
					throw std::runtime_error("glfwInit failed");
				glfwDefaultWindowHints();
				glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
				glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
				glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
				glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
				m_Window = glfwCreateWindow(64, 64, "ds_render", nullptr, nullptr);
				if (m_Window == nullptr)
				{
					glfwTerminate();
					throw std::runtime_error("glfwCreateWindow failed for a hidden OpenGL 4.3 core context");
				}
				glfwMakeContextCurrent(m_Window);
				if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0)
				{
					release();
					throw std::runtime_error("gladLoadGL failed");
				}
				glDisable(GL_FRAMEBUFFER_SRGB);
			}
			~HiddenGlWindow() { release(); }
			HiddenGlWindow(const HiddenGlWindow &) = delete;
			HiddenGlWindow &operator=(const HiddenGlWindow &) = delete;

		private:
			void release()
			{
				if (m_Window == nullptr)
					return;
				glfwMakeContextCurrent(nullptr);
				glfwDestroyWindow(m_Window);
				m_Window = nullptr;
				glfwTerminate();
			}

			GLFWwindow *m_Window = nullptr;
		};

		[[nodiscard]] std::vector<unsigned char> ReadTexture(unsigned int texture, int width, int height)
		{
			unsigned int framebuffer = 0;
			glGenFramebuffers(1, &framebuffer);
			glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
			glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
			std::vector<unsigned char> pixels;
			if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
				pixels = ReadRgba8TopDown(0, 0, width, height);
			glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
			glDeleteFramebuffers(1, &framebuffer);
			return pixels;
		}

		[[nodiscard]] glm::vec3 Vec3(const std::array<float, 3> &v) { return {v[0], v[1], v[2]}; }

		void RenderPng(
			const std::string &outputPath,
			const Matrix3 &lattice,
			const std::vector<std::string> &species,
			const Positions &positions,
			const std::string &appRoot,
			const std::string &shaderDirectory,
			const std::vector<ExtraBond> &extraBonds,
			const std::optional<Grid> &grid,
			float isoValue,
			std::array<float, 3> positiveColor,
			std::array<float, 3> negativeColor,
			float alpha,
			std::array<float, 3> target,
			float halfHeight,
			float yawDegrees,
			float pitchDegrees,
			float rollDegrees,
			int width,
			int height,
			std::array<float, 4> background,
			bool showCell,
			float bondCutoffScale,
			float ambient,
			float key,
			float fill,
			float specular,
			float saturation)
		{
			const std::size_t atomCount = positions.shape(0);
			if (species.size() != atomCount)
				throw std::invalid_argument("species and positions differ in length");

			CrystalStructure structure;
			structure.name = "ds_render";
			for (int i = 0; i < 3; ++i)
				structure.cell.vectors[i] = glm::vec3(lattice(i, 0), lattice(i, 1), lattice(i, 2));
			const glm::mat3 inverse = structure.cell.ToInverseMatrix();
			for (std::size_t i = 0; i < atomCount; ++i)
			{
				AtomSite atom;
				atom.species = species[i];
				atom.position = glm::vec3(positions(i, 0), positions(i, 1), positions(i, 2));
				atom.fractional = inverse * atom.position;
				atom.index = static_cast<int>(i);
				structure.atoms.push_back(std::move(atom));
			}
			structure.bondSettings.globalCutoffScale = bondCutoffScale;

			HiddenGlWindow window;

			AssetManager assets(Path::FromUtf8(appRoot));
			Result<RendererAssetBundle> bundle = LoadRendererAssetBundle(assets);
			if (!bundle)
				throw std::runtime_error("renderer assets: " + bundle.Error().technicalDetails);

			RegenerateAutoBonds(structure, bundle->elementPropertiesTable);
			for (const ExtraBond &extra : extraBonds)
			{
				if (extra[0] < 0 || extra[1] < 0 || static_cast<std::size_t>(std::max(extra[0], extra[1])) >= atomCount)
					throw std::invalid_argument("extra bond atom index out of range");
				Bond bond;
				bond.firstAtomIndex = static_cast<std::size_t>(extra[0]);
				bond.secondAtomIndex = static_cast<std::size_t>(extra[1]);
				bond.periodicShift = glm::ivec3(extra[2], extra[3], extra[4]);
				bond.origin = BondOrigin::Manual;
				const glm::vec3 shifted = structure.atoms[bond.secondAtomIndex].position +
					structure.cell.ToMatrix() * glm::vec3(bond.periodicShift);
				bond.lengthAngstrom = glm::length(shifted - structure.atoms[bond.firstAtomIndex].position);
				structure.bonds.push_back(bond);
			}
			const RendererStructureData data = BuildRendererStructureData(
				structure, Path::FromUtf8(outputPath), "ds_render", bundle->atomStyleTable);

			OpenGlRendererBackend backend;
			if (Result<void> init = backend.Initialize(Path::FromUtf8(shaderDirectory), bundle->primitiveMeshes); !init)
				throw std::runtime_error("backend init: " + init.Error().technicalDetails);

			std::vector<RendererWindowState::SceneDensity> densities;
			if (grid)
			{
				DensityGrid density;
				density.grid.dimensions = glm::ivec3(grid->shape(0), grid->shape(1), grid->shape(2));
				density.grid.cell = structure.cell.ToMatrix();
				density.grid.values.assign(grid->data(), grid->data() + grid->size());
				for (const float value : density.grid.values)
				{
					density.statistics.minimum = std::min(density.statistics.minimum, value);
					density.statistics.maximum = std::max(density.statistics.maximum, value);
				}
				RendererWindowState::SceneDensity scene;
				scene.id = SceneObjectId{1};
				scene.data = CreateRef<const DensityGrid>(std::move(density));
				scene.isoValue = isoValue;
				scene.positiveColor = Vec3(positiveColor);
				scene.negativeColor = Vec3(negativeColor);
				scene.alpha = alpha;
				scene.loadState = RendererWindowState::SceneDensity::LoadState::Ready;
				densities.push_back(std::move(scene));
			}

			constexpr float kDegrees = 3.14159265358979f / 180.0f;
			RendererViewCamera camera;
			camera.SetViewport(static_cast<float>(width), static_cast<float>(height));
			camera.SetProjection(CameraProjection::Orthographic);
			// Ortho half-height = distance * tan(fov/2) (RendererViewCamera::SetOrbitState), fov 45 deg.
			camera.SetOrbitState(Vec3(target), halfHeight / std::tan(22.5f * kDegrees), yawDegrees * kDegrees,
				pitchDegrees * kDegrees);
			camera.SetRoll(rollDegrees * kDegrees);

			RendererGlobalRenderSettings settings;
			settings.backgroundColor = glm::vec4(background[0], background[1], background[2], background[3]);
			settings.lighting.ambientIntensity = ambient;
			settings.lighting.keyIntensity = key;
			settings.lighting.fillIntensity = fill;
			settings.lighting.specularIntensity = specular;
			settings.colorSaturation = saturation;
			const unsigned int texture = backend.RenderWindow(
				"ds_render", data, camera, settings, width, height, true, true, showCell, false, false,
				{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, nullptr, nullptr, nullptr, nullptr, glm::vec3(0.0f),
				true, 0.3f, 45.0f, true, nullptr, true, densities, {});
			const std::vector<unsigned char> pixels = ReadTexture(texture, width, height);
			backend.Shutdown();
			if (pixels.empty())
				throw std::runtime_error("render produced no pixels");
			if (stbi_write_png(outputPath.c_str(), width, height, 4, pixels.data(), width * 4) == 0)
				throw std::runtime_error("could not write " + outputPath);
		}
	} // namespace
} // namespace DefectStudio

NB_MODULE(ds_render, module)
{
	using namespace nb::literals;
	module.doc() = "Offscreen PNG renders through the Defect Studio OpenGL backend";
	module.def("render_png", &DefectStudio::RenderPng,
		"output_path"_a, "lattice"_a, "species"_a, "positions"_a, "app_root"_a, "shader_dir"_a,
		"extra_bonds"_a = std::vector<DefectStudio::ExtraBond>{},
		"grid"_a = nb::none(), "iso"_a = 0.0f,
		"positive_color"_a = std::array<float, 3>{0.91f, 0.16f, 0.17f},
		"negative_color"_a = std::array<float, 3>{0.18f, 0.44f, 0.88f},
		"alpha"_a = 0.7f,
		"target"_a = std::array<float, 3>{0.0f, 0.0f, 0.0f}, "half_height"_a = 8.0f,
		"yaw_deg"_a = 0.0f, "pitch_deg"_a = -90.0f, "roll_deg"_a = 0.0f,
		"width"_a = 1600, "height"_a = 1600,
		"background"_a = std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f},
		"show_cell"_a = false, "bond_cutoff_scale"_a = 1.18f,
		// app defaults: ambient 0.18, key 0.55, fill 0.25, specular 0.35, saturation 1 (RendererSettings.hpp)
		"ambient"_a = 0.18f, "key"_a = 0.55f, "fill"_a = 0.25f, "specular"_a = 0.35f, "saturation"_a = 1.0f,
		"Render to `output_path` (PNG). positions Cartesian (A), lattice rows = a, b, c (A); grid C-order "
		"over the cell, drawn at +iso and -iso. Camera orthographic, half_height in A.");
}
