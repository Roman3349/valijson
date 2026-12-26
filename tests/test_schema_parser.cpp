#include <gtest/gtest.h>

#include <valijson/adapters/rapidjson_adapter.hpp>
#include <valijson/schema.hpp>
#include <valijson/schema_parser.hpp>

#include <stdexcept>
#include <string>
#include <vector>

using valijson::Schema;
using valijson::SchemaParser;
using valijson::adapters::RapidJsonAdapter;

#if VALIJSON_USE_EXCEPTIONS
namespace {

// RapidJSON is used as it can parse documents of any depth without recursion,
// while other parsers limit the depth or overflow the stack
void parseNestedSchema(const std::string &prefix, const std::string &suffix, int depth)
{
    std::string json;
    for (int i = 0; i < depth; ++i) {
        json += prefix;
    }
    json += "{}";
    for (int i = 0; i < depth; ++i) {
        json += suffix;
    }

    rapidjson::Document document;
    document.Parse<rapidjson::kParseIterativeFlag>(json.c_str());
    ASSERT_FALSE(document.HasParseError());

    Schema schema;
    SchemaParser parser;
    parser.populateSchema(RapidJsonAdapter(document), schema);
}

} // namespace

TEST(TestSchemaParser, LimitsNestingOfSchemas)
{
    // Each level adds one reference token to the path of the subschema
    EXPECT_NO_THROW(parseNestedSchema(R"({"not": )", "}", 1024));
    EXPECT_THROW(parseNestedSchema(R"({"not": )", "}", 1025), std::runtime_error);
    EXPECT_THROW(parseNestedSchema(R"({"items": )", "}", 100000), std::runtime_error);

    // Each level adds two reference tokens
    EXPECT_NO_THROW(parseNestedSchema(R"({"allOf": [)", "]}", 512));
    EXPECT_THROW(parseNestedSchema(R"({"allOf": [)", "]}", 513), std::runtime_error);
    EXPECT_THROW(parseNestedSchema(R"({"properties": {"a": )", "}}", 100000), std::runtime_error);

    // Slashes in property names are not levels
    const std::string slashes(2000, '/');
    EXPECT_NO_THROW(parseNestedSchema("{\"properties\": {\"" + slashes + "\": ", "}}", 1));
}

TEST(TestSchemaParser, RegistersIdentifiersOfFetchedDocumentsBeforeLaterReferences)
{
    rapidjson::Document document;
    document.Parse(R"({
        "allOf": [
            {"$ref": "http://example.com/a.json"},
            {"$ref": "http://example.com/canonical"}
        ]
    })");
    ASSERT_FALSE(document.HasParseError());

    std::vector<std::string> fetched;
    const auto fetchDoc = [&fetched](const std::string &uri) {
        fetched.push_back(uri);
        auto *fetchedDocument = new rapidjson::Document();
        fetchedDocument->Parse(R"({"$id": "http://example.com/canonical", "type": "object"})");
        return fetchedDocument;
    };
    const auto freeDoc = [](const rapidjson::Document *fetchedDocument) {
        delete fetchedDocument;
    };

    Schema schema;
    SchemaParser parser;
    parser.populateSchema(RapidJsonAdapter(document), schema, fetchDoc, freeDoc);
    EXPECT_EQ(std::vector<std::string>{"http://example.com/a.json"}, fetched);
}
#endif
