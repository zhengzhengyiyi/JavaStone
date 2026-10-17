#include "iostream"

using namespace std;

namespace Math {
class Vec3i {
    public:
        static Vec3i ZERO;

        Vec3i(double x, double y, double z);
        ~Vec3i();

        int compareTo(Vec3i pos);
        int getX();
        int getY();
        int getZ();

        Vec3i crossProduct(Vec3i pos);
        bool isWithinDistance(Vec3i vec, double distance);
        // bool isWithinDistance(Position pos, double distance); Position
        double getSquaredDistance(Vec3i vec);
        // double getSquaredDistance(Position pos, bool treatAsBlockPos); Position
        double getSquaredDistance(double x, double y, double z, bool treatAsBlockPos);
        int getManhattanDistance(Vec3i vec);
        string toString();

        // bool equals(ANY obj);
    
    private:
        int x;
        int y;
        int z;
};
}
