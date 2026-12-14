# Acknowledgments and external components

This is a CPU candidate for [PASSAGE](https://github.com/ThalesGroup/passage), using the public evaluator and its input contract. The evaluator is provided by THALES under the [MIT license](https://github.com/ThalesGroup/passage/blob/v1.0.0/LICENSE). Obtain it separately at release v1.0.0.

The original data used for this product have been supplied by JAXA's ALOS World 3D–30m (AW3D30). THALES processed the terrain for [PASSAGE v1.0](https://huggingface.co/datasets/thalesgroup/passage). See the [dataset terms and third-party source credits](https://huggingface.co/datasets/thalesgroup/passage/blob/c09cc5a21a55a93e7c09d47368d5f5bf75cb8fae/DATASET_LICENSE.md).

The container recipe uses the official Python images and the packages listed in `runtime.lock`. They retain their respective licenses. No terrain, reference solutions, third-party wheels or binary images are distributed in this repository.
