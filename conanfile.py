from conan import ConanFile
from conan.tools.cmake import CMakeDeps, CMakeToolchain


class ParticlesDependencies(ConanFile):
    """Зависимости приложения; исходники проекта не упаковываются в Conan."""

    required_conan_version = ">=2.0"
    settings = "os", "compiler", "build_type", "arch"
    options = {"with_tests": [True, False], "with_bench": [True, False]}
    default_options = {"with_tests": True, "with_bench": True, "boost/*:header_only": True}

    def requirements(self):
        self.requires("boost/1.87.0")
        if self.options.with_tests:
            self.requires("gtest/1.15.0")
        if self.options.with_bench:
            self.requires("benchmark/1.9.1")

    def generate(self):
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        toolchain.user_presets_path = False
        toolchain.variables["PARTICLES_DEPENDENCY_PROVIDER"] = "CONAN"
        toolchain.variables["PARTICLES_BUILD_TESTS"] = bool(self.options.with_tests)
        toolchain.variables["PARTICLES_BUILD_BENCH"] = bool(self.options.with_bench)
        toolchain.generate()
