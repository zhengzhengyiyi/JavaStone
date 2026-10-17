#include "util/math/Vec3i.h"
#include "iostream"

using namespace std;

namespace Math {
Vec3i::Vec3i(double x, double y, double z) : x(x), y(y), z(z) {}
Vec3i::~Vec3i() {

}

int Vec3i::getX() {
    return x;
}
int Vec3i::getY() {
    return y;
}
int Vec3i::getZ() {
    return z;
}

Vec3i Vec3i::crossProduct(Vec3i pos) {
    return Vec3i(
        this->getY() * pos.getZ() - this->getZ() * pos.getY(),
        this->getZ() * pos.getX() - this->getX() * pos.getZ(),
        this->getX() * pos.getY() - this->getY() * pos.getX()
    );
}

double Vec3i::getSquaredDistance(Vec3i vec) {
    return this -> getSquaredDistance(vec.getX(), vec.getY(), vec.getZ(), true);
}

int Vec3i::getManhattanDistance(Vec3i vec) {
    float f = abs(vec.getX() - this->x);
    float g = abs(vec.getY() - this->y);
    float h = abs(vec.getZ() - this->z);
    return (int)(f + g + h);
}

string Vec3i::toString() {
    return string("x:") + to_string(this->x) + "y:" + to_string(this->y) + "z:" + to_string(this->z);
}

double Vec3i::getSquaredDistance(double targetX, double targetY, double targetZ, bool treatAsBlockPos) {
    // If treatAsBlockPos is true, you might want to adjust by 0.5 for centering (common in Minecraft-like engines)
    // Adjust this logic if your engine treats block coordinates differently!
    double dx = this->x - targetX;
    double dy = this->y - targetY;
    double dz = this->z - targetZ;
    
    return (dx * dx) + (dy * dy) + (dz * dz);
}
}
