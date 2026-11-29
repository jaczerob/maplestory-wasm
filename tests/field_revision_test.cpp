// Native checks for public field revisions with the owner's movement echo omitted.
#include "FieldRevision.h"

#include <cstdio>
#include <cstdlib>

using jrc::game::FieldRevision;

namespace {
int failures = 0;

void check(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

FieldRevision at(uint64_t revision)
{
    FieldRevision field;
    field.reset(revision);
    return field;
}
}

int main()
{
    {
        auto field = at(5);
        check(field.next(6) && field.current() == 6, "next revision applies");
        check(!field.next(8) && field.current() == 6, "gap is refused");
        check(!field.next(6) && !field.next(5) && field.current() == 6, "duplicate and stale are refused");
    }
    {
        auto field = at(5);
        check(field.omit(0) && field.current() == 5, "zero means a delta carries the motion");
        check(field.omit(6) && field.current() == 6, "an omitted next revision applies at once");
        check(field.omit(7) && field.omit(8) && field.current() == 8, "consecutive omitted revisions apply");
        check(field.next(9), "a delta follows omitted revisions");
    }
    {
        auto field = at(5);
        check(field.omit(7) && field.current() == 5, "an omitted revision waits for an earlier delta");
        check(field.next(6) && field.current() == 6, "the earlier delta applies");
        check(field.next(8) && field.current() == 8, "the next delta skips the omitted revision");
        check(!field.next(8), "a skipped revision does not repeat");
    }
    {
        auto field = at(5);
        check(!field.omit(5) && !field.omit(4), "a revision already passed cannot be omitted");
        check(field.omit(7) && !field.omit(7), "a revision is omitted once");
        check(!field.next(9) && field.current() == 5, "omitting does not bridge a missing delta");
    }
    {
        auto field = at(5);
        check(field.omit(7), "omitted before a new snapshot");
        field.reset(5);
        check(field.next(6) && !field.next(8), "a snapshot forgets omitted revisions");
    }
    if (failures) return EXIT_FAILURE;
    std::puts("field revision tests passed");
    return EXIT_SUCCESS;
}
