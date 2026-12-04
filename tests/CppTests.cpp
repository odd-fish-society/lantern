// The C++ producer: what it reads from each construct of the house style,
// and a golden per library (tests/cpp/).

#include "hamr/test.h"
#include "lantern/Cpp.h"
#include "lantern_cpp_fixtures.embed.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace lantern_cpp_tests {

	using namespace lantern;

	namespace {

		cpp::Result ScanText(std::string_view text, bool plain = false)
		{
			cpp::Options o;
			o.Source = "x.h";
			o.Plugin = "x";
			o.PlainComments = plain;
			return cpp::Scan(text, o);
		}

		const doc::Entry* Find(const cpp::Result& r, std::string_view id)
		{
			for (const doc::Entry& e : r.Entries)
				if (e.Id == id)
					return &e;
			return nullptr;
		}

		std::string Fixture(std::string_view name)
		{
			for (size_t i = 0; i < lantern_cpp_fixtures_count; i++)
				if (std::string_view(lantern_cpp_fixtures_files[i].name) == name)
					return std::string(reinterpret_cast<const char*>(lantern_cpp_fixtures_files[i].data), lantern_cpp_fixtures_files[i].size);
			return {};
		}

	} // namespace

	TEST_CASE("cpp: namespaces, types, members and functions with their /// docs")
	{
		const cpp::Result r = ScanText(R"(
namespace demo {
	/// A pool of workers. It runs jobs.
	class Pool : public Base
	{
	public:
		/// Starts `count` workers.
		explicit Pool(int count);
		/// Runs a job; false when the pool stops.
		[[nodiscard]] bool Submit(Job job, int priority = 0) const;
		/// How many are running.
		int Running = 0;
	private:
		void Internal();
		int m_Secret = 3;
	};

	/// A free function.
	inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

	// An engineering note, not a doc.
	void Undocumented();
}
)");
		CHECK(r.Warnings.empty());
		const doc::Entry* pool = Find(r, "type:demo::Pool");
		REQUIRE(pool);
		CHECK(pool->Brief == "A pool of workers.");
		CHECK(pool->Body == "It runs jobs.");
		CHECK(pool->Signature == "class Pool : public Base");
		CHECK(pool->Source == "x.h:4");
		const doc::Entry* ctor = Find(r, "method:demo::Pool.Pool");
		REQUIRE(ctor);
		CHECK(ctor->Signature == "Pool(int count)");
		const doc::Entry* submit = Find(r, "method:demo::Pool.Submit");
		REQUIRE(submit);
		CHECK(submit->Signature == "bool Submit(Job job, int priority = 0) const");
		const doc::Entry* running = Find(r, "member:demo::Pool.Running");
		REQUIRE(running);
		CHECK(running->Type == "int");
		CHECK(running->Default == "0");
		CHECK_FALSE(Find(r, "method:demo::Pool.Internal"));
		CHECK_FALSE(Find(r, "member:demo::Pool.m_Secret"));
		const doc::Entry* lerp = Find(r, "function:demo::Lerp");
		REQUIRE(lerp);
		CHECK(lerp->Signature == "float Lerp(float a, float b, float t)");
		const doc::Entry* undocumented = Find(r, "function:demo::Undocumented");
		REQUIRE(undocumented);
		CHECK(undocumented->Brief.empty());
	}

	TEST_CASE("cpp: plain // blocks and trailing comments document with PlainComments")
	{
		const char* text = R"(
namespace lib {
	// The frame a client runs in.
	struct Frame
	{
		uint64_t Index = 0;  // frames begun
		double Delta = 0.0;  // seconds since the last
	};

	enum class Phase : uint8_t
	{
		Begin, // before input
		// The update.
		Update,
		End = 7,
	};
}
)";
		const cpp::Result plain = ScanText(text, true);
		CHECK(Find(plain, "type:lib::Frame")->Brief == "The frame a client runs in.");
		CHECK(Find(plain, "member:lib::Frame.Index")->Brief == "frames begun");
		CHECK(Find(plain, "member:lib::Frame.Delta")->Default == "0.0");
		const doc::Entry* phase = Find(plain, "enum:lib::Phase");
		REQUIRE(phase);
		CHECK(phase->Type == "uint8_t");
		CHECK(Find(plain, "enumerator:lib::Phase.Begin")->Brief == "before input");
		CHECK(Find(plain, "enumerator:lib::Phase.Update")->Brief == "The update.");
		CHECK(Find(plain, "enumerator:lib::Phase.End")->Default == "7");
		// Without PlainComments a // block is an engineering note.
		const cpp::Result strict = ScanText(text);
		CHECK(Find(strict, "type:lib::Frame")->Brief.empty());
		CHECK(Find(strict, "member:lib::Frame.Index")->Brief.empty());
	}

	TEST_CASE("cpp: templates, overloads, operators, aliases, constants and macros")
	{
		const cpp::Result r = ScanText(R"(
/// Squares a value.
#define SQUARE(x) ((x) * (x))
/// The value's bigger twin.
#define TWICE(x) ((x) * 2)
/// A run of #define lines under one doc shares it.
#define THRICE(x) ((x) * 3)
#define FOURFOLD(x) ((x) * 4)

#define UNDOCUMENTED 1

namespace m {
	/// Adds.
	template <typename T>
	T Add(T a, T b);
	T Add(T a, T b, T c);
	/// A handle.
	using Handle = uint32_t;
	/// The largest.
	inline constexpr int kMax = 8;
	struct V
	{
		/// Equal.
		bool operator==(const V& other) const;
		V& operator=(const V&) = delete;
		/// Calls.
		int operator()(int x) const;
	};
}
)");
		CHECK(r.Warnings.empty());
		CHECK(Find(r, "macro:SQUARE")->Signature == "SQUARE(x)");
		CHECK(Find(r, "macro:TWICE"));
		CHECK(Find(r, "macro:FOURFOLD")->Brief == "A run of #define lines under one doc shares it.");
		CHECK_FALSE(Find(r, "macro:UNDOCUMENTED"));
		const doc::Entry* add = Find(r, "function:m::Add");
		REQUIRE(add);
		CHECK(add->Signature == "template <typename T> T Add(T a, T b)\nT Add(T a, T b, T c)");
		CHECK(add->Brief == "Adds.");
		const doc::Entry* handle = Find(r, "type:m::Handle");
		REQUIRE(handle);
		CHECK(handle->Type == "uint32_t");
		CHECK(handle->Flags == std::vector<std::string>{ "Alias" });
		const doc::Entry* max = Find(r, "constant:m::kMax");
		REQUIRE(max);
		CHECK(max->Type == "int");
		CHECK(max->Default == "8");
		CHECK(Find(r, "method:m::V.operator=="));
		CHECK_FALSE(Find(r, "method:m::V.operator="));
		CHECK(Find(r, "method:m::V.operator()")->Signature == "int operator()(int x) const");
	}

	TEST_CASE("cpp: #if branches carry their condition; internal namespaces are left out")
	{
		const cpp::Result r = ScanText(R"(
#ifndef GUARD_H
#define GUARD_H
namespace m {
#if defined(FEATURE)
	/// With the feature.
	void On();
#else
	/// Without it.
	void Off();
#endif
	namespace detail {
		/// Internal.
		void Hidden();
	}
	namespace {
		void Anonymous();
	}
}
#endif
)");
		CHECK(Find(r, "function:m::On")->Flags == std::vector<std::string>{ "#if defined(FEATURE)" });
		CHECK(Find(r, "function:m::Off")->Flags == std::vector<std::string>{ "#if !(defined(FEATURE))" });
		CHECK_FALSE(Find(r, "function:m::detail::Hidden"));
		CHECK_FALSE(Find(r, "function:m::Anonymous"));
		CHECK_FALSE(Find(r, "macro:GUARD_H"));
	}

	TEST_CASE("cpp: a declaration it cannot read is a warning with its line")
	{
		const cpp::Result r = ScanText("namespace m {\n\tint = 3;\n}\n");
		REQUIRE(r.Warnings.size() == 1);
		CHECK(r.Warnings[0].Line == 2);
	}

	TEST_CASE("cpp: operator definitions, 2-D arrays and qualified internal namespaces")
	{
		const cpp::Result r = ScanText(R"(
namespace h::rhi {
	/// Flags.
	constexpr Usage& operator|=(Usage& a, Usage b) { return a = Usage(int(a) | int(b)); }
	/// Or.
	constexpr Usage operator|(Usage a, Usage b) { return Usage(int(a) | int(b)); }
	struct Desc
	{
		/// The clear values.
		float ClearValues[8][4] = {};
		/// Same.
		bool operator==(const Desc& other) const
		{
			return true;
		}
		/// Not the same.
		bool operator!=(const Desc& other) const { return !(*this == other); }
	};
}
namespace h::detail {
	void Hidden();
}
)");
		CHECK(r.Warnings.empty());
		CHECK(Find(r, "function:h::rhi::operator|=")->Signature == "constexpr Usage& operator|=(Usage& a, Usage b)");
		CHECK(Find(r, "function:h::rhi::operator|"));
		const doc::Entry* clear = Find(r, "member:h::rhi::Desc.ClearValues");
		REQUIRE(clear);
		CHECK(clear->Type == "float[8][4]");
		CHECK(Find(r, "method:h::rhi::Desc.operator==")->Signature == "bool operator==(const Desc& other) const");
		CHECK(Find(r, "method:h::rhi::Desc.operator!=")->Brief == "Not the same.");
		CHECK_FALSE(Find(r, "function:h::detail::Hidden"));
	}

	TEST_CASE("cpp golden: each library's header reads as its golden says")
	{
		const bool update = std::getenv("LANTERN_UPDATE_GOLDENS") != nullptr;
		for (const char* name : { "loom.h", "hearth_Loop.h", "tmath_Projection.h", "hamr_test.h", "wisp_Animation.h" })
		{
			INFO(name);
			const std::string header = Fixture(name);
			REQUIRE(!header.empty());
			cpp::Options o;
			o.Source = std::string("tests/cpp/headers/") + name;
			o.Plugin = "golden";
			o.PlainComments = true;
			const cpp::Result r = cpp::Scan(header, o);
			CHECK(r.Warnings.empty());
			const std::string json = doc::WriteEntriesJson(r.Entries);
			const std::string golden = std::string(name) + ".json";
			if (update)
			{
				std::ofstream(std::string("tests/cpp/golden/") + golden, std::ios::binary) << json;
				continue;
			}
			const std::string expected = Fixture(golden);
			REQUIRE(!expected.empty());
			CHECK(json == expected);
		}
	}

} // namespace lantern_cpp_tests
