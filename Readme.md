# Procedural Flower Generation

A C++ OpenGL application that generates procedural 3D flowers and trees using L-Systems. This project features real-time interaction via ImGui, allowing users to modify L-System rules, iterate generations, and adjust visual parameters on the fly.

![Procedural Tree Demo](assets/Procedural_Tree.gif)

## Features

- **Procedural Generation**: Uses L-Systems (Lindenmayer Systems) to generate complex branching structures.
- **Real-time Customization**: 
  - Adjust recursion depth (generations).
  - Modify branch angle, length, and radius.
  - Select from predefined L-System rules.
- **3D Rendering**: 
  - Dynamic geometry generation (cylinders for branches).
  - Vertex coloring for distinct tree parts (brown branches, green leaves, red flowers).
  - Lighting and shadowing effects.
- **Interactive UI**: Built with Dear ImGui for easy parameter tuning.
- **Camera Control**: Navigate the 3D scene to view the models from any angle.

## Gallery

| | |
|:-------------------------:|:-------------------------:|
| ![Screenshot 1](assets/screenshot_1.png) | ![Screenshot 2](assets/screenshot_2.png) |
| ![Screenshot 3](assets/screenshot_3.png) | ![Screenshot 4](assets/screenshot_4.png) |

## Build Instructions

This project uses CMake. Ensure you have CMake and a C++ compiler installed.

1. **Clone the repository** (if you haven't already):
   ```bash
   git clone <repository_url>
   cd Procedural_Flower
   ```

2. **Create a build directory**:
   ```bash
   mkdir build
   cd build
   ```

3. **Configure and Build**:
   ```bash
   cmake ..
   make
   ```

4. **Run the Application**:
   ```bash
   ./Procedural_Flower
   ```
   *(Note: The executable name may vary based on your CMake configuration. Check the `build` directory.)*

## Dependencies

- **OpenGL**: Core graphics library.
- **GLFW**: Window creation and context management.
- **GLEW** / **GLAD**: OpenGL extension loading (check specific implementation).
- **GLM**: Mathematics library for graphics software.
- **Dear ImGui**: Immediate Mode GUI for C++.

## Usage

- Launch the application.
- Use the ImGui panel to change the L-System rules or adjust sliders for angle and length.
- Drag the sliders to see real-time updates to the tree structure.
- Use the mouse/keyboard to rotate and move the camera around the generated model.
