#include "render/TreeModel.h"

TreeModel::TreeModel(const TreeMeshData &mesh)
    : trunk_(mesh.trunk), leaves_(mesh.leaves), flowers_(mesh.flowers) {}

void TreeModel::draw() const {
  trunk_.draw();
  leaves_.draw();
  flowers_.draw();
}
