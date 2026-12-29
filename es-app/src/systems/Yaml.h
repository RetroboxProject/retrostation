#pragma once
#ifndef ES_APP_SYSTEMS_YAML_H
#define ES_APP_SYSTEMS_YAML_H

#include <string>
#include <utility>
#include <vector>

// A reader for the subset of YAML that the files of the configuration of the systems use
// (config/systems.yml, config/emulators.yml and their .d folders).
//
// The frontend ships no YAML library, and it does not need one: what these files have is
// mappings, sequences and scalars, which is all that this reads.
//
// What it understands, and nothing else (it is what config/README.md tells the user):
//
//   key: value              a mapping entry
//   key:                    a nested mapping or sequence, in the lines below it (deeper)
//   - value                 an item of a sequence
//   - key: value            an item of a sequence that is a mapping
//   "text" / 'text'         a scalar with spaces or with a ": " inside, in quotes
//   # comment               to the end of the line, outside quotes
//   [] / {}                 an empty sequence / an empty mapping
//
// Anchors, aliases, tags, block scalars (| and >) and the flow style with content ([a, b]) are
// not read: a file that uses them fails with the line it failed at, and the frontend says which
// one it is instead of loading half of it.
namespace Yaml
{
	struct Node
	{
		enum class Type { Null, Scalar, Mapping, Sequence };

		Type type = Type::Null;

		// (a scalar, and what "null" / "~" mean when the node is empty)
		std::string value;

		// (the order of the file is kept: the first emulator of a console is its default, and so on)
		std::vector<std::pair<std::string, Node>> entries;
		std::vector<Node> items;

		int line = 0;

		bool isNull() const { return type == Type::Null; }
		bool isScalar() const { return type == Type::Scalar; }
		bool isMapping() const { return type == Type::Mapping; }
		bool isSequence() const { return type == Type::Sequence; }

		// The entry of a mapping, nullptr when it is not there (or this is not a mapping)
		const Node* get(const std::string& key) const;

		// A scalar as text, or `fallback` when this is not a scalar
		std::string asString(const std::string& fallback = "") const;
		bool asBool(bool fallback = false) const;
		long asInt(long fallback = 0) const;

		// The scalars of a sequence, or the words of a scalar ("a b c": the lists of the files can be
		// written in one line, which is how the extensions of a console are)
		std::vector<std::string> asList() const;
	};

	// False with the reason and the line in `error` when the text cannot be read
	bool parse(const std::string& text, Node& out, std::string& error);
}

#endif // ES_APP_SYSTEMS_YAML_H
