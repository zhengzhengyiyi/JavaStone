#include "render/BlockModelResolver.h"
#include <cstdio>
int main() {
    render::BlockModelResolver::initialize("assets");
    const auto& m = render::BlockModelResolver::forBlockState(
        "minecraft:brown_mushroom_block",
        "down=true;east=true;north=true;south=true;up=true;west=true");
    printf("resolved=%d elements=%zu\n", (int)m.resolved, m.elements.size());
    for (size_t i = 0; i < m.elements.size(); ++i) {
        const auto& e = m.elements[i];
        printf("el%zu box=(%.3f %.3f %.3f)-(%.3f %.3f %.3f) rotAxis=%d rotDeg=%.1f\n",
               i, e.x0, e.y0, e.z0, e.x1, e.y1, e.z1, e.rotAxis, e.rotAngleDeg);
        for (int d = 0; d < 6; ++d)
            if (e.faces[d])
                printf("   face dir=%d u=[%.2f,%.2f] v=[%.2f,%.2f] tex=%s cull=%d\n",
                       d, e.faces[d]->u0, e.faces[d]->u1, e.faces[d]->v0, e.faces[d]->v1,
                       e.faces[d]->texture.c_str(), e.faces[d]->cullDir);
    }
    return 0;
}
