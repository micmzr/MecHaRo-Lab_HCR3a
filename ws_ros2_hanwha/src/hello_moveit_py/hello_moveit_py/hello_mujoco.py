import time
import os
from ament_index_python.packages import get_package_share_directory

import rclpy
from rclpy.logging import get_logger
from moveit.core.robot_state import RobotState
from moveit.planning import (
    MoveItPy,
)

def plan_and_execute(
    robot,
    planning_component,
    logger,
    single_plan_parameters=None,
    multi_plan_parameters=None,
    sleep_time=0.0,
):
    logger.info("Planning trajectory")
    if multi_plan_parameters is not None:
        plan_result = planning_component.plan(
            multi_plan_parameters=multi_plan_parameters
        )
    elif single_plan_parameters is not None:
        plan_result = planning_component.plan(
            single_plan_parameters=single_plan_parameters
        )
    else:
        plan_result = planning_component.plan()

    # execute the plan
    if plan_result:
        logger.info("Executing plan")
        robot_trajectory = plan_result.trajectory
        robot.execute(robot_trajectory, controllers=[])
    else:
        logger.error("Planning failed")

    time.sleep(sleep_time)

def main():
    rclpy.init()
    logger = get_logger("hello_mujoco.pose_goal")

    robot = MoveItPy(node_name="hello_mujoco")
    robot_arm = robot.get_planning_component("manipulator")
    logger.info("MoveItPy instance created")

    pkg_share = get_package_share_directory('hcr3a')
    scene_file_path = os.path.join(pkg_share, 'worlds', 'moveit_scene.scene')
    planning_scene_monitor = robot.get_planning_scene_monitor()
    with planning_scene_monitor.read_write() as scene:
        scene.load_geometry_from_file(scene_file_path)
        scene.current_state.update()


    # set plan start state to current state
    robot_arm.set_start_state_to_current_state()

    robot_model = robot.get_robot_model()
    goal_state = RobotState(robot_model)
    joint_values = [-3.14, -1.57, 0, 0, 0, 0]
    goal_state.set_joint_group_positions("manipulator", joint_values)

    robot_arm.set_start_state_to_current_state()
    robot_arm.set_goal_state(robot_state=goal_state)

    plan_and_execute(robot, robot_arm, logger, sleep_time=3.0)

    joint_values = [-2.47837, -0.3316125578789226, -1.4486232791552935, 5.916666164260777, -1.0471975511965976, 0.6632251157578452]
    # joint_values = [-4.660029, 4.607669, -0.575959, 3.979351, -4.660029, 0.122173]
    goal_state.set_joint_group_positions("manipulator", joint_values)

    robot_arm.set_start_state_to_current_state()
    robot_arm.set_goal_state(robot_state=goal_state)

    plan_and_execute(robot, robot_arm, logger, sleep_time=3.0)

    joint_values = [-1.5009831567151233, -0.4363323129985824, -0.5759586531581288, 5.7246799465414, -1.5533430342749535, 1.53588974175501]
    # joint_values = [-4.660029, 4.607669, -0.575959, 3.979351, -4.660029, 0.122173]
    goal_state.set_joint_group_positions("manipulator", joint_values)

    robot_arm.set_start_state_to_current_state()
    robot_arm.set_goal_state(robot_state=goal_state)

    plan_and_execute(robot, robot_arm, logger, sleep_time=3.0)

    # set pose goal with PoseStamped message
    from geometry_msgs.msg import PoseStamped

    pose_goal = PoseStamped()
    pose_goal.header.frame_id = "base_link"


    # pose_goal.pose.orientation.x = 0.26787
    # pose_goal.pose.orientation.y = -0.654076
    # pose_goal.pose.orientation.z = 0.65484
    # pose_goal.pose.orientation.w = -0.267606
    # pose_goal.pose.position.x = 0.430377
    # pose_goal.pose.position.y = -0.150136
    # pose_goal.pose.position.z = 0.0177264

    pose_goal.pose.orientation.x = 0.5
    pose_goal.pose.orientation.y = -0.5
    pose_goal.pose.orientation.z = 0.5
    pose_goal.pose.orientation.w = -0.5
    pose_goal.pose.position.x = -0.15
    pose_goal.pose.position.y = 0.45
    pose_goal.pose.position.z = 0.1

    # -0.1500 0.4500 0.0000

    robot_arm.set_goal_state(pose_stamped_msg=pose_goal, pose_link="tool0")

    # plan to goal
    plan_and_execute(robot, robot_arm, logger, sleep_time=3.0)

    pose_goal.pose.position.z = 0.05

    robot_arm.set_goal_state(pose_stamped_msg=pose_goal, pose_link="tool0")

    # plan to goal
    plan_and_execute(robot, robot_arm, logger, sleep_time=3.0)

if __name__ == '__main__':
    main()
