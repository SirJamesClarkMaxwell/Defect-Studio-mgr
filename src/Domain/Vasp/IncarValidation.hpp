#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Domain/Vasp/IncarDocument.hpp"

namespace DefectStudio::Vasp
{
	enum class IncarTagType
	{
		String,
		Bool,
		Int,
		Float,
		IntArray,
		FloatArray,
	};

	// One row of install/app/data/vasp/incar_tags.yaml.
	struct IncarTagInfo
	{
		std::string tag; // upper case
		IncarTagType type = IncarTagType::String;
		std::string category;
		std::string defaultValue; // as VASP documents it, may be an expression ("max(ENMAX)")
		std::string unit;
		std::string description;
		std::vector<std::string> allowed; // upper case; empty = any value of the type
	};
	using IncarTagDatabase = std::map<std::string, IncarTagInfo>;

	// What the INCAR's folder offers the consistency checks; unknown parts stay empty.
	struct IncarContext
	{
		std::optional<int> atomCount;    // from POSCAR
		std::optional<int> speciesCount; // POSCAR species blocks
		bool hasWavecar = false;
		bool hasChgcar = false;
	};

	struct IncarProblem
	{
		enum class Severity
		{
			Warning,
			Error,
		};
		Severity severity = Severity::Warning;
		std::string tag; // empty for whole-file problems
		std::string message;
	};

	// Checks a value against its database type and allowed list; empty when it fits.
	[[nodiscard]] std::optional<std::string> CheckIncarValue(const IncarTagInfo &info, std::string_view value);

	// Duplicates, unknown tags, type/allowed-value errors, and consistency: MAGMOM count, LDAU array lengths,
	// NSW/IBRION, ICHARG/ISTART input files, hybrid ALGO, tetrahedron smearing in a relaxation.
	[[nodiscard]] std::vector<IncarProblem> ValidateIncar(
		const IncarDocument &document, const IncarTagDatabase &database, const IncarContext &context);
} // namespace DefectStudio::Vasp
