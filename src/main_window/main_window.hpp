#pragma once
#include <QMainWindow>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <QVTKOpenGLNativeWidget.h>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <vector>

// Главное окно: загрузка модели и параметров, настройка масштаба, просмотр и экспорт.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget* parent = nullptr);
    ~MainWindow() = default;

private slots:
    // Действия, вызываемые кнопками интерфейса или изменением масштаба.
    void open_file_dialog();
    void open_print_dialog();
    void refresh_3d_view();
    void open_parameters_dialog();
    void export_print_stl();
    //экспорт кнопки
    void export_obj(); 
    void export_stl();
    void export_ply();
    void export_vtk();
    void export_vtu();

private:
    void setup_ui();
    void show_welcome_box();
    bool has_fluids = false; // Показывает, загружены ли значения для раскраски ячеек.
    std::vector<int> current_dims; // Размеры сетки по осям X, Y и Z.
    std::vector<float> current_coords; // Координаты концов пилларов из COORD.
    std::vector<float> current_zcorn; // Глубины углов ячеек из ZCORN.
    std::vector<float> current_actnum; // Признак активности каждой ячейки из ACTNUM.
    std::vector<float> current_fluids; // Значения свойства, используемые для раскраски.
    bool has_print_mesh = false; // Сейчас в сцене печатное тело, а не сетка ячеек.
    std::vector<double> print_vertices; // Треугольники печатного тела, 9 чисел на грань.
    QComboBox* filterCombo;
    QDoubleSpinBox* printSizeSpin;
    QDoubleSpinBox* printPitchSpin;
    QDoubleSpinBox* printVerticalSpin;
    QCheckBox* printLargestOnly;

    // Виджеты и компоненты VTK, которые обновляются при перестроении сцены.
    QVTKOpenGLNativeWidget* vtkWidget;
    vtkSmartPointer<vtkRenderer> renderer;
    QDoubleSpinBox* zScaleSpin;
    QLabel* statusLabel;
};