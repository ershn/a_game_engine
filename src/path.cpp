#include "path.hpp"
#include "time.hpp"

namespace Age::Core
{
void move_along_path(TransformRef &transform_ref, PathFollower &path_follower)
{
    Transform &transform{transform_ref.transform()};
    Math::Vector3 offset_to_target{path_follower.target_position - transform.position};

    if (Math::length(offset_to_target) <= path_follower.target_min_distance)
    {
        if (path_follower.target_index == path_follower.path.size() - 1)
        {
            if (path_follower.repeat_path == false)
                return;

            path_follower.target_index = 0;
            path_follower.target_position = path_follower.path[0];
            offset_to_target = path_follower.target_position - transform.position;
        }
        else
        {
            ++path_follower.target_index;
            path_follower.target_position = path_follower.path[path_follower.target_index];
            offset_to_target = path_follower.target_position - transform.position;
        }
    }

    transform.position += Math::normalize(offset_to_target) * (path_follower.move_speed * Time::delta_time());
}
} // namespace Age::Core
