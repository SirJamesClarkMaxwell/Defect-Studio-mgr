#include "Core/dspch.hpp"

#include "IO/VaspFolder.hpp"

#include <filesystem>
#include <format>
#include <system_error>

#include "IO/TextFileIO.hpp"

namespace DefectStudio::VaspFolder
{
	namespace
	{
		[[nodiscard]] bool IsFile(const std::filesystem::path &path)
		{
			std::error_code error;
			return std::filesystem::is_regular_file(path, error);
		}

		[[nodiscard]] bool NonEmptyFile(const std::filesystem::path &path)
		{
			std::error_code error;
			return IsFile(path) && std::filesystem::file_size(path, error) > 0 && !error;
		}
	} // namespace

	bool HoldsOutputs(const Path &directory)
	{
		const std::filesystem::path dir = directory.Native();
		return IsFile(dir / "OUTCAR") || IsFile(dir / "OSZICAR") || IsFile(dir / "vasprun.xml") ||
			NonEmptyFile(dir / "CONTCAR");
	}

	bool IsProtectedFile(const Path &file)
	{
		return IsFile(file.Native()) && HoldsOutputs(file.parent_path());
	}

	Path NextFreeSibling(const Path &directory)
	{
		const std::filesystem::path dir = directory.Native();
		for (int index = 2;; ++index)
		{
			std::filesystem::path candidate = dir;
			candidate += std::format("-{}", index);
			std::error_code error;
			if (!std::filesystem::exists(candidate, error))
				return Path::FromResolved(candidate);
		}
	}

	bool CreateInputCopy(const Path &source, const Path &target, bool contcarAsPoscar,
		const std::map<std::string, std::string> &overrides, std::string &error)
	{
		const std::filesystem::path from = source.Native();
		const std::filesystem::path to = target.Native();
		std::error_code ec;
		if (std::filesystem::exists(to, ec))
		{
			error = "folder już istnieje: " + target.String();
			return false;
		}
		if (!std::filesystem::create_directories(to, ec))
		{
			error = "nie można utworzyć " + target.String() + ": " + ec.message();
			return false;
		}
		for (const char *name : {"INCAR", "KPOINTS", "POSCAR", "POTCAR"})
		{
			std::filesystem::path input = from / name;
			if (std::string_view(name) == "POSCAR" && contcarAsPoscar && NonEmptyFile(from / "CONTCAR"))
				input = from / "CONTCAR";
			if (overrides.contains(name) || !IsFile(input))
				continue;
			if (!std::filesystem::copy_file(input, to / name, std::filesystem::copy_options::none, ec))
			{
				error = std::format("kopiowanie {} nieudane: {}", name, ec.message());
				return false;
			}
		}
		for (const auto &[name, text] : overrides)
			if (!TextFileIO::Save(target / Path::FromUtf8(name), text, error))
				return false;
		return true;
	}
} // namespace DefectStudio::VaspFolder
